// =====================================================================
// rp2040_main.cpp — běh na Picu.
// ---------------------------------------------------------------------
// Rozdělení jader je záměr celé architektury:
//   Core 0  emuluje a na konci snímku zavolá video_publish();
//   Core 1  vyzvedne snímek, vykreslí ho do VGA framebufferu, obsluhuje
//           USB host a kreslí menu.
//
// Start je pro všechny stroje stejný:
//   1. Core 0 nastaví takt, Core 1 rozjede VGA, USB a zvuk;
//   2. Core 1 přehraje úvodní animaci a nabídne výběr stroje;
//   3. Core 1 alokuje obrazovou pipeline a zavolá prepare() stroje
//      (EPROM, monitor ze SD, ...);
//   4. Core 0 zavolá boot() a rozběhne emulaci.
// Jiný stroj se vybere restartem Pica z menu (Scroll Lock).
//
// Core 0 se nikdy nedotkne pixelu ani USB. Pořadí startu hlídá
// clock_ready: VGA si PIO děličky počítá z aktuálního sysclk, takže se
// nesmí rozběhnout dřív, než Core 0 takt nastaví.
// =====================================================================
#include <Arduino.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/critical_section.h"
#include "hardware/clocks.h"
#include "hardware/watchdog.h"
#include "hardware/structs/watchdog.h"

#include "vga.h"
#include "usb_keyboard_host.h"
#if !PICOM8_KEYBOARD_MATRIX
#include "usb_keyboard_detect_screen.h"
#endif
#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
#include "sn76489.h"
#endif

extern "C" {
#include "core/machine.h"
#include "core/video.h"
#include "cpu_overlay.h"
#include "emulation_profile.h"
#include "hid_keys.h"
#include "menu.h"
#include "settings.h"
#include "tape_overlay.h"
#include "usb_keyboard_input.h"
}

#ifndef PICOM8_SYS_CLOCK_KHZ
#define PICOM8_SYS_CLOCK_KHZ (F_CPU / 1000u)
#endif

#ifndef PICOM8_AUDIO_PIN
#define PICOM8_AUDIO_PIN 7u
#endif

#ifndef PICOM8_VGA_SYNC_COMPOSITE
#define PICOM8_VGA_SYNC_COMPOSITE 0
#endif

// Obraz zabírá GP0..GP(PICOM8_VGA_RGB_BITS-1) na barvu a hned za nimi
// sync; při odděleném HSYNC/VSYNC ještě jeden pin navíc. Zvuk musí být
// až nad tím, jinak by ho PIO přepsalo barvou.
#define PICOM8_VGA_LAST_VIDEO_PIN \
    (PICOM8_VGA_RGB_BITS + (PICOM8_VGA_SYNC_COMPOSITE ? 0u : 1u))

#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO && \
    PICOM8_AUDIO_PIN <= PICOM8_VGA_LAST_VIDEO_PIN
#error "PICOM8_AUDIO_PIN collides with the VGA pins of this board profile"
#endif

// Naposledy vybraný stroj přežije restart z menu ve scratch registru
// watchdogu (po vypnutí napájení se smaže). Registry 4–7 používá SDK.
#define LAST_MACHINE_SCRATCH  0
#define LAST_MACHINE_MAGIC    0x504D3800u   // "PM8\0"

static const machine_iface_t *M;
static critical_section_t video_lock;
static volatile bool clock_ready;
static volatile bool machine_chosen;
static volatile bool machine_ready;

static volatile bool want_menu;
static volatile bool menu_done;
static volatile menu_exit_t menu_result;

static void video_lock_enter(void) { critical_section_enter_blocking(&video_lock); }
static void video_lock_exit(void) { critical_section_exit(&video_lock); }

// The watchdog scratch survives a reboot; the SD setting survives power-off.
static int last_machine_index(void) {
    uint32_t value = watchdog_hw->scratch[LAST_MACHINE_SCRATCH];
    if ((value & 0xFFFFFF00u) == LAST_MACHINE_MAGIC) {
        int index = (int)(value & 0xFFu);
        return index < machine_count ? index : 0;
    }
    char name[32];
    if (picom8_setting_get("machine", name, sizeof name))
        for (int i = 0; i < machine_count; ++i)
            if (!strcmp(machine_list[i]->name, name)) return i;
    return 0;
}

static void remember_machine_index(int index) {
    watchdog_hw->scratch[LAST_MACHINE_SCRATCH] =
        LAST_MACHINE_MAGIC | (uint32_t)(index & 0xFF);
    picom8_setting_set("machine", machine_list[index]->name);
}

// Set before a reboot that must start the remembered machine directly: its
// CPU overlay could not be loaded over a heap the previous choice had grown.
#define AUTOSTART_SCRATCH 1
#define AUTOSTART_MAGIC   0x504D3841u   // "PM8A"

static bool take_autostart(void) {
    bool set = watchdog_hw->scratch[AUTOSTART_SCRATCH] == AUTOSTART_MAGIC;
    watchdog_hw->scratch[AUTOSTART_SCRATCH] = 0;
    return set;
}

// Core 0 předá menu Core 1 a počká, jak dopadne.
static menu_exit_t open_runtime_menu(void) {
#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
    sn76489_audio_suspend();
#endif
    menu_result = MENU_EXIT_RESUME;
    menu_done = false;
    want_menu = true;
    while (!menu_done) tight_loop_contents();
    menu_exit_t result = menu_result;
    want_menu = false;
#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
    sn76489_audio_resume();
#endif
    emuprof_reset();
    return result;
}

// Měření rychlosti emulace. Snímky počítá Core 0 podle vlastních hodin,
// takže se pozná, jestli stroj běží na svých 50 Hz a kolik z rozpočtu
// snímku spotřebuje. Menu to ukazuje v patičce.
static volatile uint32_t perf_fps_x10;
static volatile uint32_t perf_load_percent;

static void perf_account(uint64_t work_us) {
    static uint64_t window_start;
    static uint64_t window_work;
    static uint32_t window_frames;

    uint64_t now = time_us_64();
    if (window_start == 0) window_start = now;
    window_work += work_us;
    ++window_frames;

    uint64_t elapsed = now - window_start;
    if (elapsed < 1000000u) return;

    perf_fps_x10 = (uint32_t)((uint64_t)window_frames * 10000000u / elapsed);
    perf_load_percent = (uint32_t)(window_work * 100u / elapsed);
    window_start = now;
    window_work = 0;
    window_frames = 0;
}

uint32_t picom8_perf_fps_x10(void) { return perf_fps_x10; }
uint32_t picom8_perf_load_percent(void) { return perf_load_percent; }

// Emulovaná snímková frekvence je vlastnost stroje, ne monitoru.
static void pace_frame(void) {
    static uint64_t next_us;
    const int fps = M->fps_now ? M->fps_now() : M->fps;
    const uint32_t frame_us = 1000000u / (uint32_t)fps;
    uint64_t now = time_us_64();
    if (next_us == 0 || now > next_us + 100000) next_us = now;
    next_us += frame_us;
    if (now < next_us) sleep_us(next_us - now);
}

// ---------------------------------------------------------------------
// Core 0 — emulace
// ---------------------------------------------------------------------
void setup() {
    set_sys_clock_khz(PICOM8_SYS_CLOCK_KHZ, true);
    emuprof_init(clock_get_hz(clk_sys));

    critical_section_init(&video_lock);
    video_set_lock(video_lock_enter, video_lock_exit);

    usb_keyboard_input_init();
    clock_ready = true;              // teď smí Core 1 rozjet VGA

    while (!machine_chosen) tight_loop_contents();

    // boot() naváže sběrnici na procesor a nasadí paměť; teprve pak má
    // smysl resetovat, protože reset už počítá s namapovanou pamětí.
    if (M->boot) M->boot();
    else M->reset(1);
    emuprof_reset();
    machine_ready = true;
}

void loop() {
    static bool prev_menu;

    bool menu = usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU);
    bool menu_edge = menu && !prev_menu;
    prev_menu = menu;

    if (menu_edge) {
        switch (open_runtime_menu()) {
        case MENU_EXIT_RESTART:
            watchdog_reboot(0, 0, 0);
            while (true) tight_loop_contents();
        case MENU_EXIT_RESET:
            M->reset(0);
            break;
        case MENU_EXIT_NMI:
            if (M->nmi) M->nmi();
            break;
        default:
            break;
        }
        return;
    }

    uint64_t frame_start = time_us_64();
    if (M->read_input) M->read_input();

    M->run_frame();
#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
    sn76489_audio_flush();
#endif
    emuprof_frame_end();
    perf_account(time_us_64() - frame_start);
    pace_frame();
}

// ---------------------------------------------------------------------
// Core 1 — obraz, vstup a menu
// ---------------------------------------------------------------------
#if !PICOM8_KEYBOARD_MATRIX
static void detect_keyboard_before_logo(void) {
    uint32_t last_draw_ms = 0;
    uint32_t ready_since_ms = 0;
    bool ready = false;
    bool first_draw = true;
    uint8_t last_backend = 0;
    for (;;) {
        usb_keyboard_host_task();
        usb_keyboard_host_status_t status = {};
        usb_keyboard_host_get_status(&status);
        uint32_t now = (uint32_t)(time_us_64() / 1000u);
        bool mounted = status.hid_mounted != 0;
        bool changed = mounted != ready || status.backend != last_backend;
        if (mounted && !ready) ready_since_ms = now;
        ready = mounted;
        last_backend = status.backend;
        if (first_draw || changed || now - last_draw_ms >= 100u) {
            usb_keyboard_detect_draw(&status);
            first_draw = false;
            last_draw_ms = now;
        }
        // Leave the result readable before the logo. Keep servicing USB and
        // return to probing if the keyboard disappears during this pause.
        if (ready && now - ready_since_ms >= 1000u) break;
        sleep_ms(1);
    }
}

#endif

void setup1() {
    while (!clock_ready) tight_loop_contents();
    usb_keyboard_host_init();
    vga_init(VGA_SCALE_FULL);
    video_set_wide_supported(1);        // 640-pixel rows (MZ-800 640x200)
    vga_clear(0x00);
#if defined(PICOM8_ENABLE_AUDIO) && PICOM8_ENABLE_AUDIO
    sn76489_audio_init(PICOM8_AUDIO_PIN);
#endif

#if !PICOM8_KEYBOARD_MATRIX
    detect_keyboard_before_logo();
#endif
    bool autostart = take_autostart();
    if (!autostart) menu_boot_logo();
    for (;;) {
        // A cancelled VDP startup must not leave the next menu or machine
        // using its cropped 3x window.
        vga_menu_view(1);
        vga_set_window(0, 0, VGA_FB_W, VGA_FB_H, VGA_DEFAULT_SCALE);
        // A wide line source lives in the previous CPU's SRAM overlay.
        vga_set_wide(NULL);
        int index = autostart ? last_machine_index()
                              : menu_select_machine(last_machine_index());
        autostart = false;
        remember_machine_index(index);
        M = machine_list[index];
        // The CPU's SRAM code goes in first; the SRAM the other CPU would
        // use becomes heap for this machine's video and media.
        if (!picom8_cpu_overlay_load(M->cpu_name)) {
            watchdog_hw->scratch[AUTOSTART_SCRATCH] = AUTOSTART_MAGIC;
            watchdog_reboot(0, 0, 0);
            while (true) tight_loop_contents();
        }
        // Allocate video before media. Cancellation is allowed only before
        // Core 0 starts; the next video_init releases the previous snapshots.
        if (!video_init(M->video)) {
            video_release();
            menu_message("Málo RAM pro obraz:", M->name);
            continue;
        }
        if (!M->prepare || M->prepare()) break;
        // Back to the list: free the frame buffers so the heap can shrink
        // below the other CPU's code if that machine is chosen next.
        video_release();
    }
    vga_menu_view(0);
    vga_clear(0x00);

    machine_chosen = true;
    while (!machine_ready) {
        usb_keyboard_host_task();
        tight_loop_contents();
    }
}

void loop1() {
    if (want_menu) {
        menu_result = menu_run_machine(M);
        menu_done = true;
        while (want_menu) {
            usb_keyboard_host_task();
            tight_loop_contents();
        }
        vga_clear(0x00);
        return;
    }

    usb_keyboard_host_task();
    // Kreslí se jen když je co; jinak by se framebuffer přepisoval pořád
    // dokola a zbytečně soupeřil s VGA DMA o přístup do SRAM.
    tape_overlay_prepare_leds(M, (uint32_t)(time_us_64() / 1000u),
                              menu_led_mode());
    if (video_consume(&vga_framebuffer()[0][0], VGA_FB_W)) {
        if (M->draw_overlay) M->draw_overlay();
        vga_set_border(video_border_color());
        vga_set_wide(video_wide_line());
    }
}
