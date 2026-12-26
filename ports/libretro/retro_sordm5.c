// =====================================================================
// retro_sordm5.c — SORD M5 v libretro jádře picoM8.
// ---------------------------------------------------------------------
// Emulace jede z machines/sordm5/ (Z80, TMS9918A, SN76489, Z80 CTC)
// beze změny. Tady je jen to, co na desce dělá menu a SD karta:
//
//   cartridge  obsah = ROM cartridge (.bin/.rom, až 56 kB od 2000h);
//              po zasunutí studený reset jako po zapnutí. Bez obsahu
//              (Start Core) jede vestavěný BASIC-F.
//   monitor    vestavěný; <system>/sordm5/roms/monitor.rom (8 kB) má
//              přednost, stejně jako /sordm5/roms/monitor.rom na desce
//   gamepad    retro_buttons.c: D-pad = joystick 1 na portu 37h (výchozí;
//              kurzory by posílaly CTRL + znak), A = tlačítko 1,
//              B = tlačítko 2, X = mezera, Start = Enter, ostatní dle
//              voleb nebo <hra>.keys
//   obraz      TMS9918A v plných barvách, bez okraje 256×192 nebo
//              s okrajem 320×240
//   video      PAL 50 Hz (evropský M5) nebo NTSC 60 Hz (hodiny BASICu)
//   pozice     CPU, VDP, CTC, PSG, RAM a obraz cartridge
// =====================================================================
#include "retro_machine.h"
#include "retro_buttons.h"
#include "retro_audio.h"

#include "sordm5.h"
#include "z80.h"
#include "sn76489.h"
#include "hid_keys.h"

#include <stdio.h>
#include <string.h>

extern const machine_iface_t sordm5_machine;

// ---------------------------------------------------------------------
// Monitor a cartridge
// ---------------------------------------------------------------------
// Sběrnice si drží ukazatele, data proto žijí po celou dobu běhu.
static uint8_t monitor_buf[SORDM5_MONITOR_SIZE];
static int     monitor_from_file;
static uint8_t cart_buf[SORDM5_CART_MAX];
static uint32_t cart_len;           // 0 = vestavěný BASIC-F

static void load_monitor(retro_environment_t env) {
    monitor_from_file = 0;
    const char *sys = NULL;
    if (!env || !env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &sys) || !sys)
        return;
    char path[1100];
    snprintf(path, sizeof path, "%s/sordm5/roms/monitor.rom", sys);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    uint8_t extra;
    size_t n = fread(monitor_buf, 1, sizeof monitor_buf, f);
    int exact = n == sizeof monitor_buf && fread(&extra, 1, 1, f) == 0;
    fclose(f);
    monitor_from_file = exact;      // jinak vestavěný (musí být přesně 8 kB)
}

static void mount_cart(void) {
    if (cart_len) sordm5_mount_cart(cart_buf, cart_len);
    else sordm5_mount_builtin_cart();
}

// ---------------------------------------------------------------------
// Klávesy SORDu pro tlačítka handheldu
// ---------------------------------------------------------------------
// HID kódy tak, jak je překládá sordm5_keyboard.c: joystick = numerická
// 8/2/4/6 (port 37h), tlačítko 1 = numerická 5, tlačítko 2 = numerická 0
// (na stroji jsou tlačítka zapojená paralelně ke klávesám 1 a 2),
// kurzory = šipky (M5 je čte jako CTRL + znak), FUNC = Tab.
static const rb_key_t sord_keys[] = {
    { "none",    "Nic",                 0x00, 0 },
    { "fire",    "Joystick: tlačítko 1", 0x5D, 0 },     // = klávesa 1
    { "fire2",   "Joystick: tlačítko 2", 0x62, 0 },     // = klávesa 2
    { "j_up",    "Joystick: nahoru",    0x60, 0 },
    { "j_down",  "Joystick: dolů",      0x5A, 0 },
    { "j_left",  "Joystick: vlevo",     0x5C, 0 },
    { "j_right", "Joystick: vpravo",    0x5E, 0 },
    { "space",   "Mezera",              0x2C, 0 },
    { "enter",   "Enter",               0x28, 0 },
    { "up",      "Kurzor nahoru",       0x52, 0 },
    { "down",    "Kurzor dolů",         0x51, 0 },
    { "left",    "Kurzor vlevo",        0x50, 0 },
    { "right",   "Kurzor vpravo",       0x4F, 0 },
    { "shift",   "SHIFT",               0x00, HID_MOD_LSHIFT },
    { "ctrl",    "CTRL",                0x00, HID_MOD_LCTRL },
    { "func",    "FUNC",                0x2B, 0 },
    { "1", "1", 0x1E, 0 }, { "2", "2", 0x1F, 0 }, { "3", "3", 0x20, 0 },
    { "4", "4", 0x21, 0 }, { "5", "5", 0x22, 0 }, { "6", "6", 0x23, 0 },
    { "7", "7", 0x24, 0 }, { "8", "8", 0x25, 0 }, { "9", "9", 0x26, 0 },
    { "0", "0", 0x27, 0 },
    { "a", "A", 0x04, 0 }, { "b", "B", 0x05, 0 }, { "c", "C", 0x06, 0 },
    { "d", "D", 0x07, 0 }, { "e", "E", 0x08, 0 }, { "f", "F", 0x09, 0 },
    { "g", "G", 0x0A, 0 }, { "h", "H", 0x0B, 0 }, { "i", "I", 0x0C, 0 },
    { "j", "J", 0x0D, 0 }, { "k", "K", 0x0E, 0 }, { "l", "L", 0x0F, 0 },
    { "m", "M", 0x10, 0 }, { "n", "N", 0x11, 0 }, { "o", "O", 0x12, 0 },
    { "p", "P", 0x13, 0 }, { "q", "Q", 0x14, 0 }, { "r", "R", 0x15, 0 },
    { "s", "S", 0x16, 0 }, { "t", "T", 0x17, 0 }, { "u", "U", 0x18, 0 },
    { "v", "V", 0x19, 0 }, { "w", "W", 0x1A, 0 }, { "x", "X", 0x1B, 0 },
    { "y", "Y", 0x1C, 0 }, { "z", "Z", 0x1D, 0 },
};

static const rb_config_t sord_buttons = {
    .prefix = "picom8_sordm5",
    .title = "SORD M5",
    .info = "Klávesa SORDu pro toto tlačítko. Pro jednu hru: Select > "
            "Tlačítka pro tuto hru.",
    .keys = sord_keys,
    .key_count = (int)(sizeof sord_keys / sizeof sord_keys[0]),
    .defaults = { "fire", "fire2", "space", "none", "none", "none",
                  "none", "none", "enter" },
    .dpad_default = "joystick",
};

// ---------------------------------------------------------------------
// Obraz a frekvence
// ---------------------------------------------------------------------
// Framebuffer TMS9918A je 320×256: obrazovka VDP 320×240 od řádku 8,
// v ní aktivní plocha 256×192 na 32,24.
static int show_border;

static void sord_viewport(unsigned *x, unsigned *y, unsigned *w, unsigned *h) {
    if (show_border) { *x = 0;  *y = 8;  *w = 320; *h = 240; }
    else             { *x = 32; *y = 32; *w = 256; *h = 192; }
}

// Stejný počet taktů na snímek jako sordm5_run_frame().
static double sord_fps(void) {
    int hz = sordm5_fps();
    int target = ((int)SORDM5_CPU_HZ + hz / 2) / hz;
    return (double)SORDM5_CPU_HZ / (double)target;
}

// Exactly the frame length of sordm5_run_frame(), so the sample count per
// frame matches sord_fps() even though the CPU overshoots by a few T-states.
static void sord_end_frame(void) {
    int hz = sordm5_fps();
    uint32_t target = (uint32_t)(((int)SORDM5_CPU_HZ + hz / 2) / hz);
    retro_audio_psg_frame_end(target, SORDM5_CPU_HZ);
}

// ---------------------------------------------------------------------
// Volby jádra
// ---------------------------------------------------------------------
#define FIXED_OPTIONS 2
static struct retro_core_option_definition sord_options[FIXED_OPTIONS + RB_OPTION_COUNT + 1] = {
    {
        "picom8_sordm5_video",
        "Video",
        "PAL 50 Hz je evropský M5. NTSC 60 Hz srovná hodiny BASICu, který "
        "počítá snímky a čeká 60 Hz.",
        {
            { "pal",  "PAL 50 Hz" },
            { "ntsc", "NTSC 60 Hz" },
            { NULL, NULL },
        },
        "pal"
    },
    {
        "picom8_sordm5_border",
        "Okraj obrazu",
        "Bez okraje = jen obraz 256×192 na celou výšku displeje. S okrajem "
        "= celá obrazovka VDP 320×240 i s barevným rámečkem.",
        {
            { "off", "Bez okraje" },
            { "on",  "S okrajem" },
            { NULL, NULL },
        },
        "off"
    },
};

static retro_environment_t saved_env;

static const struct retro_core_option_definition *sord_get_options(
        retro_environment_t env) {
    saved_env = env;
    rb_init(&sord_buttons);
    int added = rb_fill_options(&sord_options[FIXED_OPTIONS], RB_OPTION_COUNT);
    memset(&sord_options[FIXED_OPTIONS + added], 0, sizeof sord_options[0]);
    return sord_options;
}

static const char *get_var(retro_environment_t env, const char *key) {
    struct retro_variable var = { key, NULL };
    if (env && env(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
        return var.value;
    return NULL;
}

static int sord_apply_options(retro_environment_t env) {
    int result = 0;
    rb_apply_options(env);

    const char *v = get_var(env, "picom8_sordm5_video");
    int want_hz = (v && !strcmp(v, "ntsc")) ? SORDM5_FPS_NTSC : SORDM5_FPS;
    if (want_hz != sordm5_fps()) {
        sordm5_fps_toggle();
        result |= RM_AV_CHANGED;
    }

    v = get_var(env, "picom8_sordm5_border");
    int want_border = v && !strcmp(v, "on");
    if (want_border != show_border) {
        show_border = want_border;
        result |= RM_AV_CHANGED;
    }
    return result;
}

// Firmwarové menu (prepare, runtime menu) v libretru nahrazuje RetroArch
// a menu jádra; tabulka stroje je ale odkazuje, takže tu musí existovat.
int sordm5_menu_prepare(void) { return 1; }
const machine_menu_t sordm5_menu = { 0 };

// ---------------------------------------------------------------------
// Start a obsah
// ---------------------------------------------------------------------
static void sord_before_boot(void) {
    // VDP se na desce alokuje až v prepare(); tady před bootem stroje.
    sordm5_alloc_vdp();
    load_monitor(saved_env);
    sordm5_mount_monitor(monitor_from_file ? monitor_buf : NULL);
    mount_cart();
}

static int sord_check_content(const uint8_t *data, size_t len, int *fresh,
                              char *err, size_t err_size) {
    *fresh = 0;             // reset dělá load_content po zasunutí
    if (!data || !len) {
        snprintf(err, err_size, "Prázdná cartridge");
        return 0;
    }
    if (len > SORDM5_CART_MAX) {
        snprintf(err, err_size, "Cartridge má víc než %u kB",
                 (unsigned)(SORDM5_CART_MAX / 1024u));
        return 0;
    }
    return 1;
}

// Zasunutí cartridge = stav po zapnutí, stejně jako na desce.
static int sord_load_content(const uint8_t *data, size_t len,
                             char *err, size_t err_size) {
    (void)err; (void)err_size;
    memcpy(cart_buf, data, len);
    cart_len = (uint32_t)len;
    mount_cart();
    sordm5_bus_reset(1);
    return 1;
}

static void sord_load_no_content(void) {
    cart_len = 0;
    mount_cart();
    sordm5_bus_reset(1);
}

// ---------------------------------------------------------------------
// Uložené pozice
// ---------------------------------------------------------------------
// Pozice nese i obraz cartridge, takže se obnoví přesně ten stroj,
// který byl uložen.
#define STATE_MAGIC   0x534F5244u   // "SORD"
#define STATE_VERSION 1u

typedef struct {
    uint32_t magic, version;
    z80_snapshot_state_t cpu;
    tms9918_t vdp;
    z80ctc_t ctc;
    sn76489_snapshot_t psg;
    uint32_t cart_len;
    uint32_t frame_hz;
    uint8_t cart[SORDM5_CART_MAX];
    uint8_t ram[MACHINE_RAM_SIZE];
} sord_state_t;

static size_t sord_state_size(void) { return sizeof(sord_state_t); }

static int sord_state_save(void *data, size_t size) {
    if (size < sizeof(sord_state_t) || !sordm5_vdp()) return 0;
    sord_state_t *s = (sord_state_t *)data;
    memset(s, 0, sizeof *s);
    s->magic = STATE_MAGIC;
    s->version = STATE_VERSION;
    z80_get_snapshot_state(&s->cpu);
    s->vdp = *sordm5_vdp();
    s->ctc = *sordm5_ctc();
    sn76489_get_snapshot(&s->psg);
    s->cart_len = cart_len;
    s->frame_hz = (uint32_t)sordm5_fps();
    memcpy(s->cart, cart_buf, cart_len);
    memcpy(s->ram, machine_ram, MACHINE_RAM_SIZE);
    return 1;
}

static int sord_state_load(const void *data, size_t size) {
    if (size < sizeof(sord_state_t) || !sordm5_vdp()) return 0;
    const sord_state_t *s = (const sord_state_t *)data;
    if (s->magic != STATE_MAGIC || s->version != STATE_VERSION ||
        s->cart_len > SORDM5_CART_MAX) return 0;
    cart_len = s->cart_len;
    memcpy(cart_buf, s->cart, cart_len);
    mount_cart();
    memcpy(machine_ram, s->ram, MACHINE_RAM_SIZE);
    *sordm5_vdp() = s->vdp;
    *sordm5_ctc() = s->ctc;
    z80_set_snapshot_state(&s->cpu);
    sn76489_set_snapshot(&s->psg);
    // Frekvence patří k volbám jádra; pozice ji jen nese pro úplnost.
    return 1;
}

const retro_machine_t retro_machine = {
    .machine          = &sordm5_machine,
    .menu_title       = "SORD M5 - cartridge",
    .content_ext      = "bin,rom",
    .valid_extensions = "bin|rom",
    .library_name     = "picoM8 SORD M5",
    .system_subdir    = "sordm5/carts",
    .roms_subdir      = "sordm5",
    .warmup_frames    = 0,
    .fps              = sord_fps,
    .viewport         = sord_viewport,
    .aspect           = 4.0f / 3.0f,
    .options          = sord_get_options,
    .apply_options    = sord_apply_options,
    .check_content    = sord_check_content,
    .load_content     = sord_load_content,
    .load_no_content  = sord_load_no_content,
    .end_frame        = sord_end_frame,
    .state_size       = sord_state_size,
    .state_save       = sord_state_save,
    .state_load       = sord_state_load,
    .before_boot      = sord_before_boot,
    .es = {
        .label        = "SORD M5",
        .action       = "Přidat SORD M5 do EmulationStation",
        .name         = "sordm5",
        .fullname     = "Sord M5",
        .manufacturer = "Sord",
        .release      = "1982",
        .roms_dir     = "/storage/roms/sordm5",
        .extensions   = ".bin .rom .BIN .ROM",
    },
};
