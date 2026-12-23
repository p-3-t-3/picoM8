// =====================================================================
// retro_buttons.c — tlačítka handheldu -> klávesy stroje (viz .h).
// =====================================================================
#include "retro_buttons.h"
#include "retro_keyboard.h"
#include "hid_keys.h"

#include <stdio.h>
#include <string.h>

// HID kódy D-padu, společné pro klávesové mapy všech strojů.
#define HID_KP2 0x5A
#define HID_KP4 0x5C
#define HID_KP6 0x5E
#define HID_KP8 0x60

enum { DPAD_BOTH = 0, DPAD_JOYSTICK, DPAD_CURSORS, DPAD_COUNT };
static const char *const dpad_values[DPAD_COUNT] = { "both", "joystick", "cursors" };
static const char *const dpad_labels[DPAD_COUNT] = {
    "Joystick + kurzory", "Jen joystick", "Jen kurzory" };

static const struct {
    const char *id;             // klíč v souboru .keys i přípona volby
    const char *desc;
    unsigned joypad;
} buttons[RB_BUTTONS] = {
    { "a",     "Tlačítko A",     RETRO_DEVICE_ID_JOYPAD_A },
    { "b",     "Tlačítko B",     RETRO_DEVICE_ID_JOYPAD_B },
    { "x",     "Tlačítko X",     RETRO_DEVICE_ID_JOYPAD_X },
    { "y",     "Tlačítko Y",     RETRO_DEVICE_ID_JOYPAD_Y },
    { "l1",    "Tlačítko L1",    RETRO_DEVICE_ID_JOYPAD_L },
    { "r1",    "Tlačítko R1",    RETRO_DEVICE_ID_JOYPAD_R },
    { "l2",    "Tlačítko L2",    RETRO_DEVICE_ID_JOYPAD_L2 },
    { "r2",    "Tlačítko R2",    RETRO_DEVICE_ID_JOYPAD_R2 },
    { "start", "Tlačítko Start", RETRO_DEVICE_ID_JOYPAD_START },
};

// Volba jádra pro tlačítko b má klíč <prefix>_btn_<id>; dřív Ondra
// používala „l“ a „r“ pro L1/R1, klíče se drží beze změny.
static const char *const option_suffix[RB_BUTTONS] = {
    "btn_a", "btn_b", "btn_x", "btn_y", "btn_l", "btn_r",
    "btn_l2", "btn_r2", "btn_start" };

static const rb_config_t *cfg;
static char option_keys[RB_OPTION_COUNT][64];   // [0] D-pad, [1..] tlačítka

// Platné mapování = soubor hry (game_*>= 0), jinak volba jádra.
static int button_key[RB_BUTTONS];
static int option_key[RB_BUTTONS];
static int game_key[RB_BUTTONS] = { [0 ... RB_BUTTONS - 1] = -1 };
static int dpad_mode = DPAD_BOTH;
static int option_dpad = DPAD_BOTH;
static int game_dpad = -1;

// Časování kláves s modifikátorem: nejdřív samotný modifikátor, po
// MOD_LEAD snímcích i klávesa, po puštění ještě MOD_TAIL snímků
// modifikátor. Ondřin BASIC jinak číslici (NUMBERS + písmeno) nepřijme.
#define MOD_LEAD 3
#define MOD_TAIL 3
static uint8_t held_frames[RB_BUTTONS];
static uint8_t tail_frames[RB_BUTTONS];

static char keys_path[1100];        // "" = žádná hra
static int  edit_key[RB_BUTTONS];
static int  edit_dpad;
static int  edit_reset;

static int lower_ascii(int ch) {
    return (ch >= 'A' && ch <= 'Z') ? ch - 'A' + 'a' : ch;
}

static int find_key(const char *value) {
    if (value && cfg)
        for (int k = 0; k < cfg->key_count; ++k)
            if (!strcmp(cfg->keys[k].value, value)) return k;
    return -1;
}

static int find_dpad(const char *value) {
    if (value)
        for (int d = 0; d < DPAD_COUNT; ++d)
            if (!strcmp(value, dpad_values[d])) return d;
    return -1;
}

static void recompute(void) {
    for (int b = 0; b < RB_BUTTONS; ++b)
        button_key[b] = game_key[b] >= 0 ? game_key[b] : option_key[b];
    dpad_mode = game_dpad >= 0 ? game_dpad : option_dpad;
}

static void clear_game(void) {
    for (int b = 0; b < RB_BUTTONS; ++b) game_key[b] = -1;
    game_dpad = -1;
}

void rb_init(const rb_config_t *c) {
    cfg = c;
    snprintf(option_keys[0], sizeof option_keys[0], "%s_dpad", c->prefix);
    for (int b = 0; b < RB_BUTTONS; ++b) {
        snprintf(option_keys[1 + b], sizeof option_keys[0], "%s_%s",
                 c->prefix, option_suffix[b]);
        int k = find_key(c->defaults[b]);
        option_key[b] = k < 0 ? 0 : k;
    }
    int d = find_dpad(c->dpad_default);
    option_dpad = d < 0 ? DPAD_BOTH : d;
    clear_game();
    recompute();
}

static int default_dpad(void) {
    int d = cfg ? find_dpad(cfg->dpad_default) : -1;
    return d < 0 ? DPAD_BOTH : d;
}

int rb_fill_options(struct retro_core_option_definition *defs, int max) {
    if (!cfg || max < RB_OPTION_COUNT) return 0;

    struct retro_core_option_definition *o = &defs[0];
    memset(o, 0, sizeof *o);
    o->key = option_keys[0];
    o->desc = "D-pad";
    o->info = "Co posílá D-pad: joystick, kurzorové klávesy, nebo obojí naráz.";
    for (int d = 0; d < DPAD_COUNT; ++d) {
        o->values[d].value = dpad_values[d];
        o->values[d].label = dpad_labels[d];
    }
    o->default_value = dpad_values[default_dpad()];

    for (int b = 0; b < RB_BUTTONS; ++b) {
        o = &defs[1 + b];
        memset(o, 0, sizeof *o);
        o->key = option_keys[1 + b];
        o->desc = buttons[b].desc;
        o->info = cfg->info;
        o->default_value = cfg->defaults[b];
        int k;
        for (k = 0; k < cfg->key_count && k < RETRO_NUM_CORE_OPTION_VALUES_MAX - 1; ++k) {
            o->values[k].value = cfg->keys[k].value;
            o->values[k].label = cfg->keys[k].label;
        }
    }
    return RB_OPTION_COUNT;
}

static const char *get_var(retro_environment_t env, const char *key) {
    struct retro_variable var = { key, NULL };
    if (env && env(RETRO_ENVIRONMENT_GET_VARIABLE, &var) && var.value)
        return var.value;
    return NULL;
}

void rb_apply_options(retro_environment_t env) {
    if (!cfg) return;
    int d = find_dpad(get_var(env, option_keys[0]));
    option_dpad = d < 0 ? default_dpad() : d;
    for (int b = 0; b < RB_BUTTONS; ++b) {
        int k = find_key(get_var(env, option_keys[1 + b]));
        if (k < 0) k = find_key(cfg->defaults[b]);
        option_key[b] = k < 0 ? 0 : k;
    }
    recompute();
}

static const struct retro_input_descriptor descriptors[] = {
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_UP,     "Nahoru" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_DOWN,   "Dolů" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_LEFT,   "Vlevo" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_RIGHT,  "Vpravo" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A,      "Klávesa dle nastavení (fire)" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_B,      "Klávesa dle nastavení (mezera)" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_X,      "Klávesa dle nastavení" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_Y,      "Klávesa dle nastavení" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L,      "Klávesa dle nastavení" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R,      "Klávesa dle nastavení" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_L2,     "Klávesa dle nastavení" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_R2,     "Klávesa dle nastavení" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_START,  "Klávesa dle nastavení (Enter)" },
    { 0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_SELECT, "Menu jádra" },
    { 0, 0, 0, 0, NULL },
};

const struct retro_input_descriptor *rb_descriptors(void) { return descriptors; }

void rb_map_pad(retro_input_state_t in) {
    if (!in || !cfg) return;
#define PAD(id) in(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_##id)
    // Tlačítka nejdřív: při plném reportu (6 kláves) mají přednost.
    for (int b = 0; b < RB_BUTTONS; ++b) {
        const rb_key_t *k = &cfg->keys[button_key[b]];
        int down = in(0, RETRO_DEVICE_JOYPAD, 0, buttons[b].joypad) != 0;

        if (down) {
            if (held_frames[b] < 255) ++held_frames[b];
            tail_frames[b] = (k->mods && k->usage) ? MOD_TAIL : 0;
        } else {
            held_frames[b] = 0;
            if (tail_frames[b]) {
                --tail_frames[b];
                retro_kbd_add_modifiers(k->mods);
            }
            continue;
        }

        if (k->mods) retro_kbd_add_modifiers(k->mods);
        if (k->usage && (!k->mods || held_frames[b] > MOD_LEAD))
            retro_kbd_add_usage(k->usage);
    }

    int joy = dpad_mode != DPAD_CURSORS;
    int cur = dpad_mode != DPAD_JOYSTICK;
    if (PAD(UP))    { if (joy) retro_kbd_add_usage(HID_KP8); if (cur) retro_kbd_add_usage(HID_UP); }
    if (PAD(DOWN))  { if (joy) retro_kbd_add_usage(HID_KP2); if (cur) retro_kbd_add_usage(HID_DOWN); }
    if (PAD(LEFT))  { if (joy) retro_kbd_add_usage(HID_KP4); if (cur) retro_kbd_add_usage(HID_LEFT); }
    if (PAD(RIGHT)) { if (joy) retro_kbd_add_usage(HID_KP6); if (cur) retro_kbd_add_usage(HID_RIGHT); }
#undef PAD
}

// ---------------------------------------------------------------------
// <hra>.keys — obyčejný text, dá se upravit i ručně:
//
//     # picoM8 Ondra - tlačítka pro hru
//     dpad=joystick
//     x=5
//
// Klíče: dpad, a, b, x, y, l1, r1, l2, r2, start. Co chybí, bere se
// z voleb jádra.
// ---------------------------------------------------------------------
static char *trim(char *t) {
    while (*t == ' ' || *t == '\t') ++t;
    char *e = t + strlen(t);
    while (e > t && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' ||
                     e[-1] == '\n')) *--e = '\0';
    return t;
}

void rb_content_loaded(const char *path) {
    clear_game();
    keys_path[0] = '\0';
    if (path && *path) {
        const char *slash = strrchr(path, '/');
        const char *dot = strrchr(path, '.');
        size_t stem = (dot && (!slash || dot > slash)) ? (size_t)(dot - path)
                                                       : strlen(path);
        if (stem + 6 < sizeof keys_path) {
            memcpy(keys_path, path, stem);
            memcpy(keys_path + stem, ".keys", 6);
        }
    }

    FILE *f = keys_path[0] ? fopen(keys_path, "r") : NULL;
    if (f) {
        char line[256];
        while (fgets(line, sizeof line, f)) {
            char *t = trim(line);
            if (!*t || *t == '#') continue;
            char *eq = strchr(t, '=');
            if (!eq) continue;
            *eq = '\0';
            char *k = trim(t), *v = trim(eq + 1);
            for (char *c = k; *c; ++c) *c = (char)lower_ascii((unsigned char)*c);
            for (char *c = v; *c; ++c) *c = (char)lower_ascii((unsigned char)*c);
            if (!strcmp(k, "dpad")) {
                int d = find_dpad(v);
                if (d >= 0) game_dpad = d;
                continue;
            }
            for (int b = 0; b < RB_BUTTONS; ++b)
                if (!strcmp(k, buttons[b].id)) {
                    int idx = find_key(v);
                    if (idx >= 0) game_key[b] = idx;
                }
        }
        fclose(f);
    }
    recompute();
}

int rb_has_game(void) { return keys_path[0] != '\0'; }

const char *rb_game_name(void) {
    const char *s = strrchr(keys_path, '/');
    return s ? s + 1 : keys_path;
}

// Stránka: řádky 0..8 tlačítka, 9 D-pad, 10 „výchozí“.
#define ROW_DPAD  RB_BUTTONS
#define ROW_RESET (RB_BUTTONS + 1)

static int page_count(void) { return RB_BUTTONS + 2; }

static const char *page_label(int row) {
    if (row < RB_BUTTONS) return buttons[row].desc;
    if (row == ROW_DPAD) return "D-pad";
    return "Vše výchozí";
}

static const char *page_value(int row) {
    if (row < RB_BUTTONS) return cfg->keys[edit_key[row]].label;
    if (row == ROW_DPAD) return dpad_labels[edit_dpad];
    return edit_reset ? "ANO, smazat" : "ne";
}

static void page_change(int row, int delta) {
    if (row < RB_BUTTONS) {
        edit_key[row] = (edit_key[row] + delta + cfg->key_count) % cfg->key_count;
        edit_reset = 0;
    } else if (row == ROW_DPAD) {
        edit_dpad = (edit_dpad + delta + DPAD_COUNT) % DPAD_COUNT;
        edit_reset = 0;
    } else {
        edit_reset = !edit_reset;
        if (edit_reset) {
            for (int b = 0; b < RB_BUTTONS; ++b) edit_key[b] = option_key[b];
            edit_dpad = option_dpad;
        }
    }
}

const rmenu_page_t rb_page = { page_count, page_label, page_value, page_change };

void rb_page_begin(void) {
    for (int b = 0; b < RB_BUTTONS; ++b) edit_key[b] = button_key[b];
    edit_dpad = dpad_mode;
    edit_reset = 0;
}

int rb_page_save(char *msg, size_t msg_size) {
    if (!keys_path[0]) {
        snprintf(msg, msg_size, "Nejdřív nahraj hru");
        return 0;
    }
    if (edit_reset) {
        remove(keys_path);              // nevadí, když neexistoval
        clear_game();
        recompute();
        snprintf(msg, msg_size, "Tlačítka hry smazána (výchozí)");
        return 1;
    }

    int same = edit_dpad == dpad_mode;
    for (int b = 0; b < RB_BUTTONS; ++b)
        same = same && edit_key[b] == button_key[b];
    if (same) {
        snprintf(msg, msg_size, "Beze změny");
        return 1;
    }

    FILE *f = fopen(keys_path, "w");
    if (!f) {
        snprintf(msg, msg_size, "Nelze zapsat %s", rb_game_name());
        return 0;
    }
    fprintf(f, "# picoM8 %s - tlačítka pro hru\n", cfg->title);
    fprintf(f, "dpad=%s\n", dpad_values[edit_dpad]);
    for (int b = 0; b < RB_BUTTONS; ++b)
        fprintf(f, "%s=%s\n", buttons[b].id, cfg->keys[edit_key[b]].value);
    if (fclose(f) != 0) {
        snprintf(msg, msg_size, "Chyba zápisu");
        return 0;
    }
    for (int b = 0; b < RB_BUTTONS; ++b) game_key[b] = edit_key[b];
    game_dpad = edit_dpad;
    recompute();
    snprintf(msg, msg_size, "Uloženo: %s", rb_game_name());
    return 1;
}
