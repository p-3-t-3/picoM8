// =====================================================================
// retro_ondra.c — Ondra SPO 186 v libretro jádře picoM8.
// ---------------------------------------------------------------------
// Emulace jede z machines/ondra/ beze změny. Tady je jen to, co na
// desce dělá menu a SD karta:
//
//   gamepad    retro_buttons.c: D-pad = joystick a/nebo kurzory,
//              A/B/X/Y/L1/R1/L2/R2/Start = klávesa dle voleb jádra nebo
//              souboru <hra>.keys (výchozí A = fire, B = mezera,
//              Start = Enter)
//   BIN        stejný formát i stejné chování jako bin_files.cpp:
//              bloky 0x01 (adresa, délka, data) a volitelně start 0x02;
//              RAM se namapuje přes ROM a skočí se na startovní adresu
//   EPROM      vestavěná ViLi v27, další z <system>/ondra/roms
//   pozice     surový stav CPU, sběrnice, PSG, EPROM a 64 kB RAM
// =====================================================================
#include "retro_machine.h"
#include "retro_buttons.h"

#include "ondra.h"
#include "z80.h"
#include "sn76489.h"
#include "hid_keys.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

extern const machine_iface_t ondra_machine;
void ondra_snapshot_get_time(uint64_t *tstates, uint64_t *frames);
void ondra_snapshot_set_time(uint64_t tstates, uint64_t frames);

// ---------------------------------------------------------------------
// EPROM
// ---------------------------------------------------------------------
// Vestavěná je jediná sada: ViLi v27. Další se berou z adresáře
// <system>/ondra/roms se stejným pojmenováním jako na SD kartě picoM8
// (builtin_roms.cpp): <jméno>_a.rom / <jméno>_b.rom (také -a/-b, .bin),
// velikost 2, 4 nebo 8 kB, soubor bez přípony patice jde do patice A.
// Chybějící patici doplní ViLi v27, stejně jako firmware doplňuje
// vestavěnou zálohu.
extern const uint8_t ondra_vili_v27_a[];
extern const int     ondra_vili_v27_a_len;
extern const uint8_t ondra_vili_v27_b[];
extern const int     ondra_vili_v27_b_len;

#define EPROM_BUILTIN_VALUE "ViLi v27"
#define EPROM_MAX     (RETRO_NUM_CORE_OPTION_VALUES_MAX - 1)
#define EPROM_NAME    64
#define EPROM_PATH    1024
#define SOCKET_MAX    0x2000

typedef struct {
    char name[EPROM_NAME];
    char path_a[EPROM_PATH];
    char path_b[EPROM_PATH];
    int  len_a, len_b;
} eprom_profile_t;

static eprom_profile_t profiles[EPROM_MAX];   // [0] = vestavěná ViLi v27
static int  profile_count = 1;
static int  eprom_selected;                   // index do profiles[]
static int  machine_booted;
static char eprom_error[96];

// Data aktuálně zasunutých EPROM. Sběrnice si drží ukazatel, takže
// musí žít po celou dobu běhu.
static uint8_t socket_a[SOCKET_MAX];
static uint8_t socket_b[SOCKET_MAX];

static int valid_rom_size(long len) {
    return len == 0x0800 || len == 0x1000 || len == 0x2000;
}

static int lower_ascii(int ch) {
    return (ch >= 'A' && ch <= 'Z') ? ch - 'A' + 'a' : ch;
}

// Stejná pravidla jako split_rom_name() v builtin_roms.cpp.
static int split_rom_name(const char *base, char *name, size_t name_size,
                          char *side) {
    const char *dot = strrchr(base, '.');
    if (!dot || dot == base) return 0;
    if (strcasecmp(dot + 1, "rom") != 0 && strcasecmp(dot + 1, "bin") != 0)
        return 0;

    size_t stem = (size_t)(dot - base);
    *side = 'a';
    if (stem >= 2 && (base[stem - 2] == '_' || base[stem - 2] == '-') &&
        (lower_ascii((unsigned char)base[stem - 1]) == 'a' ||
         lower_ascii((unsigned char)base[stem - 1]) == 'b')) {
        *side = (char)lower_ascii((unsigned char)base[stem - 1]);
        stem -= 2;
    }
    if (stem == 0) return 0;
    if (stem >= name_size) stem = name_size - 1;
    memcpy(name, base, stem);
    name[stem] = '\0';
    return 1;
}

// Velikost souboru bez stat() (kvůli staré glibc, viz retro_menu.c).
static long file_size(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    long len = -1;
    if (fseek(f, 0, SEEK_END) == 0) len = ftell(f);
    fclose(f);
    return len;
}

static int cmp_profiles(const void *a, const void *b) {
    return strcasecmp(((const eprom_profile_t *)a)->name,
                      ((const eprom_profile_t *)b)->name);
}

static void scan_profiles(retro_environment_t env) {
    memset(profiles, 0, sizeof profiles);
    snprintf(profiles[0].name, EPROM_NAME, "%s", EPROM_BUILTIN_VALUE);
    profile_count = 1;

    const char *sys = NULL;
    if (!env || !env(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &sys) || !sys || !*sys)
        return;

    char dir[EPROM_PATH];
    if (snprintf(dir, sizeof dir, "%s/ondra/roms", sys) >= (int)sizeof dir) return;
    DIR *d = opendir(dir);
    if (!d) return;

    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || e->d_type == DT_DIR) continue;

        char name[EPROM_NAME], side;
        if (!split_rom_name(e->d_name, name, sizeof name, &side)) continue;
        if (!strcasecmp(name, EPROM_BUILTIN_VALUE)) continue;   // kolize jmen

        char path[EPROM_PATH];
        if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name)
                >= (int)sizeof path) continue;
        long len = file_size(path);
        if (!valid_rom_size(len)) continue;

        int idx = -1;
        for (int i = 1; i < profile_count; ++i)
            if (!strcasecmp(profiles[i].name, name)) { idx = i; break; }
        if (idx < 0) {
            if (profile_count >= EPROM_MAX) continue;
            idx = profile_count++;
            snprintf(profiles[idx].name, EPROM_NAME, "%s", name);
        }
        if (side == 'b') {
            memcpy(profiles[idx].path_b, path, sizeof path);
            profiles[idx].len_b = (int)len;
        } else {
            memcpy(profiles[idx].path_a, path, sizeof path);
            profiles[idx].len_a = (int)len;
        }
    }
    closedir(d);

    if (profile_count > 2)
        qsort(&profiles[1], (size_t)(profile_count - 1), sizeof profiles[0],
              cmp_profiles);
}

static int read_socket(const char *path, int len, uint8_t *dst) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int ok = fread(dst, 1, (size_t)len, f) == (size_t)len;
    fclose(f);
    return ok;
}

// Na desce: EPROM vybraná v prepare(). Tady: profil z volby jádra.
void ondra_boot_selected(void) {
    const eprom_profile_t *p = &profiles[eprom_selected];
    const uint8_t *a = ondra_vili_v27_a;
    const uint8_t *b = ondra_vili_v27_b;
    int len_a = ondra_vili_v27_a_len;
    int len_b = ondra_vili_v27_b_len;

    eprom_error[0] = '\0';
    if (eprom_selected > 0) {
        if (p->len_a) {
            if (read_socket(p->path_a, p->len_a, socket_a)) {
                a = socket_a;
                len_a = p->len_a;
            } else {
                snprintf(eprom_error, sizeof eprom_error,
                         "EPROM %s: patici A nelze přečíst", p->name);
            }
        }
        if (p->len_b) {
            if (read_socket(p->path_b, p->len_b, socket_b)) {
                b = socket_b;
                len_b = p->len_b;
            } else {
                snprintf(eprom_error, sizeof eprom_error,
                         "EPROM %s: patici B nelze přečíst", p->name);
            }
        }
    }

    ondra_snapshot_set_time(0, 0);
    ondra_bus_init(a, len_a, b, len_b);
    machine_booted = 1;
}

// Zbytek firmwarového menu (prepare, runtime menu, kazetový overlay)
// v libretru nahrazuje RetroArch a menu jádra; stroj je ale v tabulce
// odkazuje, takže tu musí existovat.
int ondra_menu_prepare(void) { return 1; }
int ondra_tape_status(machine_tape_status_t *status) { (void)status; return 0; }
const machine_menu_t ondra_menu = { 0 };

// ---------------------------------------------------------------------
// Klávesy Ondry pro tlačítka handheldu
// ---------------------------------------------------------------------
// Klávesy jdou stejnou cestou jako USB klávesnice: HID kód + modifikátor
// -> ondra_keyboard.c -> matice. Číslice nemá Ondra samostatné: jsou to
// klávesy horní řady (Q..P) s držením NUMBERS (pravý Shift v mapě
// ondra_keyboard.c), tedy 1 = NUMBERS+Q ... 5 = NUMBERS+T ... 0 = NUMBERS+P.
static const rb_key_t ondra_keys[] = {
    { "none",    "Nic",                 0x00, 0 },
    { "fire",    "Joystick: fire",      0x62, 0 },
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
    { "numbers", "NUMBERS",             0x00, HID_MOD_RSHIFT },
    { "symbols", "SYMBOLS",             0x00, HID_MOD_LALT },
    { "cs",      "ČS",                  0x00, HID_MOD_RALT },
    { "1", "1", 0x14, HID_MOD_RSHIFT }, { "2", "2", 0x1A, HID_MOD_RSHIFT },
    { "3", "3", 0x08, HID_MOD_RSHIFT }, { "4", "4", 0x15, HID_MOD_RSHIFT },
    { "5", "5", 0x17, HID_MOD_RSHIFT }, { "6", "6", 0x1C, HID_MOD_RSHIFT },
    { "7", "7", 0x18, HID_MOD_RSHIFT }, { "8", "8", 0x0C, HID_MOD_RSHIFT },
    { "9", "9", 0x12, HID_MOD_RSHIFT }, { "0", "0", 0x13, HID_MOD_RSHIFT },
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

static const rb_config_t ondra_buttons = {
    .prefix = "picom8_ondra",
    .title = "Ondra",
    .info = "Klávesa Ondry pro toto tlačítko. Číslice = NUMBERS + horní "
            "řada. Pro jednu hru: Select > Tlačítka pro tuto hru.",
    .keys = ondra_keys,
    .key_count = (int)(sizeof ondra_keys / sizeof ondra_keys[0]),
    .defaults = { "fire", "space", "none", "none", "none", "none",
                  "none", "none", "enter" },
};

// ---------------------------------------------------------------------
// Volby jádra
// ---------------------------------------------------------------------
#define FIXED_OPTIONS 2         // EPROM, barva monitoru
static struct retro_core_option_definition ondra_options[FIXED_OPTIONS + RB_OPTION_COUNT + 1] = {
    {
        "picom8_ondra_eprom",
        "EPROM",
        "Sada EPROM. Vestavěná je ViLi v27; další se načítají z adresáře "
        "<system>/ondra/roms (jméno_a.rom, jméno_b.rom). Změna stroj "
        "restartuje. Pro jednotlivé hry se dá uložit přes Game Options.",
        { { NULL, NULL } },
        EPROM_BUILTIN_VALUE
    },
    {
        "picom8_ondra_monitor",
        "Barva monitoru",
        "Barva luminoforu černobílého obrazu.",
        {
            { "white", "Bílá" },
            { "green", "Zelená" },
            { "amber", "Jantarová" },
            { NULL, NULL },
        },
        "white"
    },
};

static const struct retro_core_option_definition *ondra_get_options(
        retro_environment_t env) {
    rb_init(&ondra_buttons);
    scan_profiles(env);
    struct retro_core_option_value *v = ondra_options[0].values;
    v[0].value = profiles[0].name;
    v[0].label = "ViLi v27 (vestavěná)";
    int n = 1;
    for (int i = 1; i < profile_count && n < RETRO_NUM_CORE_OPTION_VALUES_MAX - 1; ++i, ++n) {
        v[n].value = profiles[i].name;
        v[n].label = NULL;
    }
    v[n].value = NULL;
    v[n].label = NULL;

    int added = rb_fill_options(&ondra_options[FIXED_OPTIONS], RB_OPTION_COUNT);
    memset(&ondra_options[FIXED_OPTIONS + added], 0, sizeof ondra_options[0]);
    return ondra_options;
}

static const char *get_var(retro_environment_t env, const char *key) {
    struct retro_variable var = { key, NULL };
    if (env && env(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
        return var.value;
    return NULL;
}

static void ondra_after_boot(void);

static int ondra_apply_options(retro_environment_t env) {
    rb_apply_options(env);

    const char *v = get_var(env, "picom8_ondra_monitor");
    if (v) {
        if (!strcmp(v, "green"))      ondra_monitor_color_set(ONDRA_MONITOR_GREEN);
        else if (!strcmp(v, "amber")) ondra_monitor_color_set(ONDRA_MONITOR_AMBER);
        else                          ondra_monitor_color_set(ONDRA_MONITOR_WHITE);
    }

    int want = 0;                       // neznámá hodnota -> ViLi v27
    v = get_var(env, "picom8_ondra_eprom");
    if (v)
        for (int i = 0; i < profile_count; ++i)
            if (!strcmp(v, profiles[i].name)) { want = i; break; }

    if (want == eprom_selected) return 0;
    eprom_selected = want;
    if (!machine_booted) return 0;      // při startu nabootuje jádro samo

    // Jako save_changes() na desce: jiná EPROM = nový boot stroje.
    ondra_boot_selected();
    ondra_after_boot();

    char msg[160];
    if (eprom_error[0]) snprintf(msg, sizeof msg, "%s", eprom_error);
    else snprintf(msg, sizeof msg, "EPROM %s - stroj restartován",
                  profiles[eprom_selected].name);
    struct retro_message m = { msg, 180 };
    if (env) env(RETRO_ENVIRONMENT_SET_MESSAGE, &m);
    return RM_RESTARTED;
}

// ---------------------------------------------------------------------
// BIN — formát a chování jako bin_files.cpp, jen čte z paměti
// ---------------------------------------------------------------------
static int bin_walk(const uint8_t *d, size_t n, int apply,
                    int *has_start, char *err, size_t err_size) {
    size_t pos = 0;
    int blocks = 0;
    *has_start = 0;

    if (apply) ondra_map_ram();

    while (pos < n) {
        uint8_t type = d[pos++];
        if (type == 0x01) {
            if (n - pos < 4) {
                snprintf(err, err_size, "Neočekávaný konec hlavičky bloku");
                return 0;
            }
            uint16_t addr = (uint16_t)(d[pos] | (d[pos + 1] << 8));
            uint16_t len  = (uint16_t)(d[pos + 2] | (d[pos + 3] << 8));
            pos += 4;
            if ((uint32_t)addr + len > 0x10000u) {
                snprintf(err, err_size, "BIN blok přesahuje RAM");
                return 0;
            }
            if (n - pos < len) {
                snprintf(err, err_size, "BIN blok je kratší než hlavička");
                return 0;
            }
            if (apply) ondra_write_ram(addr, d + pos, len);
            pos += len;
            ++blocks;
        } else if (type == 0x02) {
            if (n - pos < 2) {
                snprintf(err, err_size, "Neočekávaný konec start bloku");
                return 0;
            }
            uint16_t start = (uint16_t)(d[pos] | (d[pos + 1] << 8));
            *has_start = 1;
            if (apply) ondra_jump(start);
            return 1;
        } else {
            snprintf(err, err_size, "Neznámý typ BIN bloku (0x%02X)", type);
            return 0;
        }
    }

    if (blocks > 0) return 1;
    snprintf(err, err_size, "Prázdný BIN");
    return 0;
}

// BIN se start blokem je program a chce monitor po (teplém) resetu. BIN bez něj jsou
// jen data pro běžící program a nahrají se bez resetu (stejně jako na
// desce v bin_files.cpp).
static int ondra_check_content(const uint8_t *data, size_t len, int *fresh,
                               char *err, size_t err_size) {
    int has_start = 0;
    *fresh = 0;
    if (!data || !len) {
        snprintf(err, err_size, "Prázdný BIN");
        return 0;
    }
    if (!bin_walk(data, len, 0, &has_start, err, err_size)) return 0;
    *fresh = has_start;
    return 1;
}

static int ondra_load_content(const uint8_t *data, size_t len,
                              char *err, size_t err_size) {
    int has_start;
    if (!data || !len) {
        snprintf(err, err_size, "Prázdný BIN");
        return 0;
    }
    // Nejdřív celý soubor zkontrolovat, teprve pak sahat do RAM — vadný
    // BIN nesmí rozbít běžící stroj.
    if (!bin_walk(data, len, 0, &has_start, err, err_size)) return 0;
    return bin_walk(data, len, 1, &has_start, err, err_size);
}

// ---------------------------------------------------------------------
// Uložené pozice
// ---------------------------------------------------------------------
// Pozice nese i obraz obou patic EPROM. Obnoví se tak přesně ten stroj,
// který byl uložen, bez ohledu na aktuální volbu EPROM.
#define STATE_MAGIC   0x4F4E4452u   // "ONDR"
#define STATE_VERSION 2u

typedef struct {
    uint32_t magic, version;
    z80_snapshot_state_t cpu;
    ondra_bus_state_t bus;
    sn76489_snapshot_t psg;
    uint64_t tstates, frames;
    uint8_t rom[0x4000];
    uint8_t ram[MACHINE_RAM_SIZE];
} ondra_retro_state_t;

// ondra_bus_set_state() chce obraz obou patic (2 × 8 kB) a drží si na něj
// ukazatel, takže musí žít po celou dobu běhu.
static uint8_t rom16k[0x4000];

static void ondra_after_boot(void) {
    ondra_bus_read_rom(0, rom16k, sizeof rom16k);
}

static size_t ondra_state_size(void) { return sizeof(ondra_retro_state_t); }

static int ondra_state_save(void *data, size_t size) {
    if (size < sizeof(ondra_retro_state_t)) return 0;
    ondra_retro_state_t *s = (ondra_retro_state_t *)data;
    memset(s, 0, sizeof *s);
    s->magic = STATE_MAGIC;
    s->version = STATE_VERSION;
    z80_get_snapshot_state(&s->cpu);
    ondra_bus_get_state(&s->bus);
    sn76489_get_snapshot(&s->psg);
    ondra_snapshot_get_time(&s->tstates, &s->frames);
    ondra_bus_read_rom(0, s->rom, sizeof s->rom);
    memcpy(s->ram, machine_ram, MACHINE_RAM_SIZE);
    return 1;
}

static int ondra_state_load(const void *data, size_t size) {
    if (size < sizeof(ondra_retro_state_t)) return 0;
    const ondra_retro_state_t *s = (const ondra_retro_state_t *)data;
    if (s->magic != STATE_MAGIC || s->version != STATE_VERSION) return 0;
    memcpy(rom16k, s->rom, sizeof rom16k);
    memcpy(machine_ram, s->ram, MACHINE_RAM_SIZE);
    ondra_bus_set_state(&s->bus, rom16k);
    z80_set_snapshot_state(&s->cpu);
    sn76489_set_snapshot(&s->psg);
    ondra_snapshot_set_time(s->tstates, s->frames);
    return 1;
}

// Snímek Ondry trvá 312 × 128 T při 2 MHz, tedy 50,08 Hz — ne 50.
// Frontend podle toho drží tempo a 624 vzorků na snímek sedí přesně.
static double ondra_fps(void) { return 2000000.0 / (312.0 * 128.0); }

const retro_machine_t retro_machine = {
    .machine          = &ondra_machine,
    .menu_title       = "Ondra SPO 186 - nahrát BIN",
    .content_ext      = "bin",
    .valid_extensions = "bin",
    .library_name     = "picoM8 Ondra",
    .system_subdir    = "ondra/bins",
    .roms_subdir      = "ondra",
    // ViLi v27 je po startu v klidu zhruba po 20 snímcích (změřeno na
    // ustálení obrazu); 50 snímků = 1 s s rezervou i pro pomalejší EPROM.
    .warmup_frames    = 50,
    .fps              = ondra_fps,
    .aspect           = 4.0f / 3.0f,
    .options          = ondra_get_options,
    .apply_options    = ondra_apply_options,
    .check_content    = ondra_check_content,
    .load_content     = ondra_load_content,
    .state_size       = ondra_state_size,
    .state_save       = ondra_state_save,
    .state_load       = ondra_state_load,
    .after_boot       = ondra_after_boot,
    .es = {
        .label        = "Ondra",
        .action       = "Přidat Ondru do EmulationStation",
        .name         = "ondra",
        .fullname     = "Tesla Ondra SPO 186",
        .manufacturer = "Tesla",
        .release      = "1985",
        .roms_dir     = "/storage/roms/ondra",
        .extensions   = ".bin .BIN",
    },
};
