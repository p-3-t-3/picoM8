// =====================================================================
// kernel.cpp — raspiM8 on a bare-metal Raspberry Pi 3B+ (Circle).
// ---------------------------------------------------------------------
// This is picoM8's platform/rp2040_main.cpp moved to the Pi. The machine
// side (machine_iface_t, the video snapshot pipeline, menus) is shared
// with picoM8 unchanged; only who runs where differs:
//
//   Core 0  Circle's main core, the only one taking IRQs. Plays the part
//           of picoM8's Core 1: USB keyboard, menus, rendering snapshots
//           into the framebuffer (video_consume), PWM audio refills.
//   Core 1  Emulation only, the part of picoM8's Core 0: read_input,
//           run_frame, frame pacing. No interrupts ever land here.
//   Core 2  HDMI scanout: scales the framebuffer, flips on vsync.
//   Core 3  Idle.
//
// Start-up follows picoM8: boot logo, machine selection, video_init(),
// prepare(), then boot() on the emulation core. "Restart picoM8" in the
// runtime menu reboots the Pi; the last machine is kept on the SD card.
// =====================================================================
#include "kernel.h"

#include "circle_usb.h"
#include "circle_joystick.h"
#include "circle_vga.h"
#include <circle/gpiopin.h>

extern "C" {
#include "core/machine.h"
#include "core/video.h"
#include "hid_keys.h"
#include "menu.h"
#include "fb_draw.h"
#include "sd_files.h"
#include "sn76489.h"
#include "usb_keyboard_host.h"
#include "usb_keyboard_input.h"
#include "joystick.h"
#include "vga.h"
#include "compat/pico/critical_section.h"
#include "compat/pico/stdlib.h"
}

#include <fatfs/ff.h>

// Last selected machine, one ASCII digit. picoM8 keeps it in a watchdog
// scratch register; the Pi has nothing that survives a reboot except the
// card.
#define LAST_MACHINE_FILE "SD:/raspim8.cfg"

static const char FromKernel[] = "raspiM8";

static const machine_iface_t *M;
static critical_section_t video_lock;
static volatile bool machine_chosen;
static volatile bool machine_ready;

static volatile bool want_menu;
static volatile bool menu_done;
static volatile menu_exit_t menu_result;
static volatile bool want_restart;

// The flags below hand work between cores. ARM may reorder plain stores,
// so a barrier publishes everything written before a flag is raised
// (e.g. M before machine_chosen) and orders reads after it is seen.
static inline void barrier(void) { __sync_synchronize(); }

static void video_lock_enter(void) { critical_section_enter_blocking(&video_lock); }
static void video_lock_exit(void) { critical_section_exit(&video_lock); }

// ---------------------------------------------------------------------
// Last machine
// ---------------------------------------------------------------------
static int last_machine_index(void) {
    FIL file;
    if (f_open(&file, LAST_MACHINE_FILE, FA_READ) != FR_OK) return 0;
    char ch = 0;
    UINT got = 0;
    f_read(&file, &ch, 1, &got);
    f_close(&file);
    int index = (got == 1 && ch >= '0' && ch <= '9') ? ch - '0' : 0;
    return index < machine_count ? index : 0;
}

static void remember_machine_index(int index) {
    if (index == last_machine_index()) return;   // spare the card
    FIL file;
    if (f_open(&file, LAST_MACHINE_FILE, FA_WRITE | FA_CREATE_ALWAYS) != FR_OK)
        return;
    char ch = (char)('0' + index);
    UINT put = 0;
    f_write(&file, &ch, 1, &put);
    f_close(&file);
}

// ---------------------------------------------------------------------
// Emulation speed, shown in the menu footer (menu.h)
// ---------------------------------------------------------------------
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

extern "C" uint32_t picom8_perf_fps_x10(void) { return perf_fps_x10; }
extern "C" uint32_t picom8_perf_load_percent(void) { return perf_load_percent; }

// The emulated frame rate belongs to the machine, not to the display.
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
// Core 1 — emulation
// ---------------------------------------------------------------------

// Core 1 hands the menu to Core 0 and waits for the outcome.
static menu_exit_t open_runtime_menu(void) {
    sn76489_audio_suspend();
    menu_result = MENU_EXIT_RESUME;
    menu_done = false;
    barrier();
    want_menu = true;
    while (!menu_done) {
    }
    barrier();
    menu_exit_t result = menu_result;
    want_menu = false;
    sn76489_audio_resume();
    return result;
}

static void emulation_loop(void) {
    bool prev_menu = false;

    for (;;) {
        bool menu = usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU);
        bool menu_edge = menu && !prev_menu;
        prev_menu = menu;

        if (menu_edge) {
            switch (open_runtime_menu()) {
            case MENU_EXIT_RESTART:
                want_restart = true;
                for (;;) {
                }
            case MENU_EXIT_RESET:
                M->reset(0);
                break;
            case MENU_EXIT_NMI:
                if (M->nmi) M->nmi();
                break;
            default:
                break;
            }
            continue;
        }

        uint64_t frame_start = time_us_64();
        if (M->read_input) M->read_input();

        M->run_frame();
        perf_account(time_us_64() - frame_start);
        pace_frame();
    }
}

static void draw_joystick_test(uint8_t state) {
    static const char *labels[] = {
        "UP     DE9 1   GPIO6", "DOWN   DE9 2   GPIO7",
        "LEFT   DE9 3   GPIO8", "RIGHT  DE9 4   GPIO9",
        "FIRE   DE9 6   GPIO16"
    };
    fb_draw_begin();
    vga_clear(C_BG);
    fb_draw_text(24, 24, "JOYSTICK TEST", C_TEXT, C_BG, 2, 0);
    fb_draw_text(24, 52, "Atari/C64 | one fire button", C_DIM, C_BG, 1, 0);
    for (unsigned i = 0; i < 5; ++i) {
        const bool pressed = (state & (1u << i)) != 0;
        const int y = 88 + (int)i * 24;
        fb_draw_text(24, y, labels[i], C_TEXT, C_BG, 1, 0);
        fb_draw_text(240, y, pressed ? "PRESS" : "---",
                     pressed ? C_ACCENT : C_DIM, C_BG, 1, 0);
    }
    fb_draw_text(24, 224, "Enter = start emulation", C_TEXT, C_BG, 1, 0);
}

void CRaspiM8Cores::Run(unsigned core) {
    switch (core) {
    case 1:
        while (!machine_chosen) {
        }
        barrier();
        // boot() binds the bus to the CPU and maps memory; only then does
        // a reset make sense.
        if (M->boot) M->boot();
        else M->reset(1);
        barrier();
        machine_ready = true;
        emulation_loop();
        break;

    case 2:
        raspim8_vga_scanout_loop();
        break;

    default:
        break;
    }
}

// ---------------------------------------------------------------------
// Core 0 — devices, menus, rendering
// ---------------------------------------------------------------------
CKernel::CKernel(void)
    : m_Timer(&m_Interrupt),
      m_Logger(m_Options.GetLogLevel(), &m_Timer),
      m_USBHCI(&m_Interrupt, &m_Timer, TRUE),
      m_EMMC(&m_Interrupt, &m_Timer, &m_ActLED),
      m_FrameBuffer(RASPIM8_DISPLAY_W, RASPIM8_DISPLAY_H, 8,
                    RASPIM8_DISPLAY_W, 2 * RASPIM8_DISPLAY_H),
      m_Sound(&m_Interrupt),
      m_Cores(CMemorySystem::Get()) {
    m_ActLED.Blink(3);      // alive
}

boolean CKernel::Initialize(void) {
    // No CScreenDevice: the frame buffer belongs to the emulator. The log
    // goes to the serial console (GPIO14/15, 115200 Bd).
    boolean ok = m_Serial.Initialize(115200);
    if (ok) ok = m_Logger.Initialize(&m_Serial);
    if (ok) ok = m_Interrupt.Initialize();
    if (ok) ok = m_Timer.Initialize();
#if defined(RASPIM8_VGA_RGB222) && RASPIM8_VGA_RGB222
    if (ok) {
        static const unsigned dpi_pins[] = { 2, 3, 10, 11, 18, 19, 26, 27 };
        for (unsigned pin : dpi_pins) {
            CGPIOPin dpi(pin, GPIOModeAlternateFunction2);
            dpi.SetPullMode(GPIOPullModeOff);
        }
    }
#endif
    if (ok) {
        ok = raspim8_vga_attach(&m_FrameBuffer);
        if (!ok) m_Logger.Write(FromKernel, LogError, "Display frame buffer failed");
    }
    // Apply joystick inputs after firmware display setup, including DPI.
    if (ok) raspim8_joystick_init();
    if (ok) {
        ok = m_USBHCI.Initialize();
        if (!ok) m_Logger.Write(FromKernel, LogError, "USB host failed");
    }
    if (ok && !m_EMMC.Initialize())
        m_Logger.Write(FromKernel, LogWarning, "SD card not available");
    return ok;
}

TShutdownMode CKernel::Run(void) {
    m_Logger.Write(FromKernel, LogNotice, "raspiM8, built " __DATE__ " " __TIME__);

    critical_section_init(&video_lock);
    video_set_lock(video_lock_enter, video_lock_exit);
    usb_keyboard_input_init();

    raspim8_usb_attach(&m_USBHCI);
    usb_keyboard_host_init();
    vga_init(VGA_SCALE_FULL);
    vga_clear(0x00);

    bool video_test = m_Options.GetAppOptionDecimal("videotest", 0) != 0;
    if (video_test) {
        raspim8_vga_test_pattern();
        fb_draw_begin();
        fb_fill_rect(32, 233, 256, 14, C_BG);
        fb_draw_text(40, 237, "Video test | Enter = start", C_TEXT, C_BG, 1, 1);
    }

    // Generator first (it registers its sample callback), then the DMA.
    sn76489_audio_init(0);
    if (!m_Sound.Start())
        m_Logger.Write(FromKernel, LogWarning, "PWM sound failed to start");

    // Cores 1 and 2: scanout starts now, emulation waits for a machine.
    if (!m_Cores.Initialize()) {
        m_Logger.Write(FromKernel, LogPanic, "Cannot start secondary cores");
        return ShutdownHalt;
    }

    if (video_test) {
        m_Logger.Write(FromKernel, LogNotice, "Video test; Enter starts emulation");
        while (!usb_keyboard_input_usage_held(HID_ENTER) &&
               !usb_keyboard_input_usage_held(HID_KP_ENTER)) {
            usb_keyboard_host_task();
            sleep_ms(1);
        }
        while (usb_keyboard_input_usage_held(HID_ENTER) ||
               usb_keyboard_input_usage_held(HID_KP_ENTER)) {
            usb_keyboard_host_task();
            sleep_ms(1);
        }
        vga_menu_view(0);
    }

    if (m_Options.GetAppOptionDecimal("joysticktest", 0) != 0) {
        m_Logger.Write(FromKernel, LogNotice, "Joystick test; Enter starts emulation");
        uint8_t previous = 0xffu;
        while (!usb_keyboard_input_usage_held(HID_ENTER) &&
               !usb_keyboard_input_usage_held(HID_KP_ENTER)) {
            const uint8_t state = joystick_read();
            if (state != previous) {
                draw_joystick_test(state);
                previous = state;
            }
            usb_keyboard_host_task();
            sleep_ms(10);
        }
        while (usb_keyboard_input_usage_held(HID_ENTER) ||
               usb_keyboard_input_usage_held(HID_KP_ENTER)) {
            usb_keyboard_host_task();
            sleep_ms(1);
        }
    }

    sd_card_init();

    menu_boot_logo();
    for (;;) {
        vga_menu_view(1);
        vga_set_window(0, 0, VGA_FB_W, VGA_FB_H, VGA_DEFAULT_SCALE);
        int index = menu_select_machine(last_machine_index());
        remember_machine_index(index);
        M = machine_list[index];
        m_Logger.Write(FromKernel, LogNotice, "Machine: %s", M->name);
        // Returning to selection is safe before the emulation core starts.
        if (!video_init(M->video)) {
            menu_message("Málo RAM pro obraz:", M->name);
            continue;
        }
        if (!M->prepare || M->prepare()) break;
    }
    vga_menu_view(0);
    vga_clear(0x00);

    barrier();
    machine_chosen = true;
    while (!machine_ready) usb_keyboard_host_task();

    for (;;) {
        if (want_restart) return ShutdownReboot;

        if (want_menu) {
            barrier();
            menu_result = menu_run_machine(M);
            barrier();
            menu_done = true;
            while (want_menu && !want_restart) usb_keyboard_host_task();
            vga_clear(0x00);
            continue;
        }

        usb_keyboard_host_task();
        if (video_consume(&vga_framebuffer()[0][0], VGA_FB_W)) {
            if (M->draw_overlay) M->draw_overlay();
        }
    }
}
