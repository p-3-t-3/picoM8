// =====================================================================
// libretro_core.c — picoM8 jako libretro jádro (RetroArch, ArkOS, ...).
// ---------------------------------------------------------------------
// Na desce picoM8 drží smyčku platform/rp2040_main.cpp: Core 0 emuluje,
// Core 1 kreslí, mezi nimi video_publish()/video_consume(). Tady je
// totéž v jednom vlákně a v rytmu frontendu:
//
//   retro_run():  vstupy -> HID report -> read_input()
//                 run_frame()            (uprostřed volá video_publish)
//                 video_consume()        -> 1 B/pixel RGB222
//                 RGB222 -> RGB565 přes tabulku -> video_cb
//                 vzorky z retro_audio   -> audio_batch_cb
//
// Stroj o libretru neví nic; všechno strojové je v retro_<stroj>.c.
// =====================================================================
#include "libretro.h"
#include "retro_machine.h"
#include "retro_keyboard.h"
#include "retro_audio.h"
#include "retro_menu.h"
#include "retro_es.h"
#include "retro_buttons.h"

#include "machine.h"
#include "video.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Verzi dodává Makefile podle stroje (každý stroj = vlastní jádro).
#ifndef PICOM8_VERSION
#define PICOM8_VERSION "0.0"
#endif

static const retro_machine_t *RM = &retro_machine;

static retro_environment_t        env_cb;
static retro_video_refresh_t      video_cb;
static retro_audio_sample_t       audio_cb;
static retro_audio_sample_batch_t audio_batch_cb;
static retro_input_poll_t         input_poll_cb;
static retro_input_state_t        input_state_cb;
static retro_log_printf_t         log_cb;

// Framebuffer stroje (1 B/pixel, RGB222) a výstup pro frontend (RGB565).
static rmenu_fb_t machine_fb;
static rmenu_fb_t menu_fb;
static uint16_t   out_fb[VGA_FB_H * VGA_FB_W];
static uint16_t   rgb565[256];

static char content_dir[1024];
static char game_path[1024];     // naposledy nahraná hra, "" = žádná
static int  game_loaded;
static int  select_prev;
// Select byl během držení zkombinován s jiným tlačítkem (hotkey frontendu).
static int  select_combo;

// Ticho pro snímky, kdy je otevřené menu (frontend dostává zvuk dál).
static int16_t silence[2 * 1024];

static void log_msg(enum retro_log_level level, const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (log_cb) log_cb(level, "[picoM8] %s\n", buf);
    else fprintf(stderr, "[picoM8] %s\n", buf);
}

static void notify(const char *msg, unsigned frames) {
    struct retro_message m = { msg, frames };
    if (env_cb) env_cb(RETRO_ENVIRONMENT_SET_MESSAGE, &m);
}

// Paleta framebufferu -> RGB565:
//   0x00–0x3F  RGB222 (Ondra, menu): úrovně 0/85/170/255 jako DAC desky,
//   0xE0–0xEF  plné barvy TMS9918A (SORD M5, MSX). VDP se kvůli tomu
//              překládá s HDMI paletou (tms9918.c, RASPIM8), která dává
//              každé barvě vlastní index místo kvantizace do RGB222.
// tms_dim: tytéž barvy TMS9918A zaokrouhlené do RGB222 — jen pro
// ztlumené pozadí pod menu, které počítá s RGB222.
static const uint8_t tms_rgb[16][3] = {
    {   0,   0,   0 }, {   0,   0,   0 }, {  33, 200,  66 }, {  94, 220, 120 },
    {  84,  85, 237 }, { 125, 118, 252 }, { 212,  82,  77 }, {  66, 235, 245 },
    { 252,  85,  84 }, { 255, 121, 120 }, { 212, 193,  84 }, { 230, 206, 128 },
    {  33, 176,  59 }, { 201,  91, 186 }, { 204, 204, 204 }, { 255, 255, 255 },
};
static const uint8_t tms_dim[16] = {
    0x00, 0x00, 0x09, 0x1D, 0x17, 0x27, 0x25, 0x1F,
    0x35, 0x3A, 0x29, 0x3E, 0x09, 0x26, 0x2A, 0x3F
};
static uint8_t to_rgb222[256];

static uint16_t pack565(unsigned r8, unsigned g8, unsigned b8) {
    return (uint16_t)(((r8 >> 3) << 11) | ((g8 >> 2) << 5) | (b8 >> 3));
}

static void build_palette(void) {
    for (unsigned c = 0; c < 256; ++c) {
        unsigned r = (c >> 4) & 3u, g = (c >> 2) & 3u, b = c & 3u;
        rgb565[c] = pack565(r * 85u, g * 85u, b * 85u);
        to_rgb222[c] = (uint8_t)(c & 0x3Fu);
    }
    for (unsigned i = 0; i < 16; ++i) {
        rgb565[0xE0 + i] = pack565(tms_rgb[i][0], tms_rgb[i][1], tms_rgb[i][2]);
        to_rgb222[0xE0 + i] = tms_dim[i];
    }
}

// Výřez framebufferu stroje, který jde do frontendu.
static void viewport(unsigned *x, unsigned *y, unsigned *w, unsigned *h) {
    if (RM->viewport) { RM->viewport(x, y, w, h); return; }
    *x = 0;
    *y = 0;
    *w = RM->machine->video->width;
    *h = RM->machine->video->height;
}

static double machine_fps(void) {
    return RM->fps ? RM->fps() : (double)RM->machine->fps;
}

// ---------------------------------------------------------------------
// Volby jádra (v1 s popisky, pro staré frontendy fallback na v0)
// ---------------------------------------------------------------------
static void set_core_options(void) {
    const struct retro_core_option_definition *defs = RM->options(env_cb);
    unsigned version = 0;
    if (!env_cb(RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION, &version))
        version = 0;
    if (version >= 1) {
        env_cb(RETRO_ENVIRONMENT_SET_CORE_OPTIONS, (void *)defs);
        return;
    }

    // v0: "Popis; hodnota1|hodnota2", výchozí hodnota první.
    static struct retro_variable vars[32];
    static char texts[32][768];
    int n = 0;
    for (const struct retro_core_option_definition *o = defs;
         o->key && n < 31; ++o, ++n) {
        char *t = texts[n];
        size_t used = (size_t)snprintf(t, sizeof texts[n], "%s; %s",
                                       o->desc, o->default_value);
        for (int i = 0; o->values[i].value && used < sizeof texts[n]; ++i) {
            if (!strcmp(o->values[i].value, o->default_value)) continue;
            used += (size_t)snprintf(t + used, sizeof texts[n] - used,
                                     "|%s", o->values[i].value);
        }
        vars[n].key = o->key;
        vars[n].value = t;
    }
    vars[n].key = NULL;
    vars[n].value = NULL;
    env_cb(RETRO_ENVIRONMENT_SET_VARIABLES, vars);
}

static void set_av_info(void);

static void check_options(int force) {
    bool updated = false;
    if (force ||
        (env_cb(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &updated) && updated)) {
        int r = RM->apply_options(env_cb);
        if (r & RM_RESTARTED) retro_audio_discard();
        if ((r & RM_AV_CHANGED) && !force) set_av_info();
    }
}

// ---------------------------------------------------------------------
// Soubory
// ---------------------------------------------------------------------
static uint8_t *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *data = NULL;
    long size;
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 &&
        size <= 0x20000 && fseek(f, 0, SEEK_SET) == 0) {
        data = (uint8_t *)malloc((size_t)size);
        if (data && fread(data, 1, (size_t)size, f) != (size_t)size) {
            free(data);
            data = NULL;
        }
        if (data) *len = (size_t)size;
    }
    fclose(f);
    return data;
}

static void emulate_frame(int with_input);

// Nahraje soubor do stroje:
//   1. přečíst a zkontrolovat — vadný soubor nesmí zrušit běžící hru,
//   2. u spustitelného obsahu teplý reset (jako tlačítko RESET, RAM
//      zůstává) a pár snímků ROM, aby proběhla její inicializace
//      (videořádky v 8253, porty, systémové proměnné v RAM, případně
//      kopie systémové ROM v RAM); data pro běžící program jdou do
//      stroje jak je,
//   3. teprve pak nahrát a spustit.
// Bez kroku 2 dostal nový program stroj ve stavu, v jakém ho nechal ten
// předchozí, a některé se rozběhly až na druhý pokus.
static int load_path(const char *path, char *err, size_t err_size) {
    size_t len = 0;
    uint8_t *data = read_file(path, &len);
    if (!data) {
        snprintf(err, err_size, "Soubor nelze přečíst");
        return 0;
    }
    int fresh = 1;
    if (RM->check_content &&
        !RM->check_content(data, len, &fresh, err, err_size)) {
        free(data);
        return 0;
    }

    if (fresh) {
        RM->machine->reset(0);
        for (int i = 0; i < RM->warmup_frames; ++i) emulate_frame(0);
        retro_audio_discard();
    }

    int ok = RM->load_content(data, len, err, err_size);
    free(data);
    if (ok) {
        rb_content_loaded(path);
        snprintf(game_path, sizeof game_path, "%s", path);
        retro_audio_discard();
    }
    return ok;
}

static void set_dir_from_path(const char *path) {
    snprintf(content_dir, sizeof content_dir, "%s", path);
    char *slash = strrchr(content_dir, '/');
#ifdef _WIN32
    char *bslash = strrchr(content_dir, '\\');
    if (!slash || (bslash && bslash > slash)) slash = bslash;
#endif
    if (slash) *slash = '\0';
    else snprintf(content_dir, sizeof content_dir, ".");
}

static int dir_exists(const char *path) {
    DIR *d = opendir(path);
    if (!d) return 0;
    closedir(d);
    return 1;
}

static void set_dir_from_system(void) {
    const char *sys = NULL;
    if (!env_cb(RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY, &sys) || !sys || !*sys) {
        snprintf(content_dir, sizeof content_dir, ".");
        return;
    }

    char base[1024];
    snprintf(base, sizeof base, "%s", sys);
    size_t len = strlen(base);
    while (len > 1 && base[len - 1] == '/') base[--len] = '\0';

    char cand[1024 + 64];
    if (RM->system_subdir) {
        int n = snprintf(cand, sizeof cand, "%s/%s", base, RM->system_subdir);
        if (n > 0 && (size_t)n < sizeof content_dir && dir_exists(cand)) { memcpy(content_dir, cand, (size_t)n + 1); return; }
    }
    if (RM->roms_subdir) {
        char *slash = strrchr(base, '/');
        if (slash && slash != base) {
            *slash = '\0';
            int n = snprintf(cand, sizeof cand, "%s/%s", base, RM->roms_subdir);
            *slash = '/';
            if (n > 0 && (size_t)n < sizeof content_dir && dir_exists(cand)) { memcpy(content_dir, cand, (size_t)n + 1); return; }
        }
    }
    snprintf(content_dir, sizeof content_dir, "%s", base);
}

// ---------------------------------------------------------------------
// Emulace
// ---------------------------------------------------------------------
static void present(const rmenu_fb_t fb) {
    unsigned x0, y0, w, h;
    viewport(&x0, &y0, &w, &h);
    for (unsigned y = 0; y < h; ++y)
        for (unsigned x = 0; x < w; ++x)
            out_fb[y * w + x] = rgb565[fb[y0 + y][x0 + x]];
    video_cb(out_fb, w, h, w * sizeof(uint16_t));
}

static void present_machine_fb(void) { present((const uint8_t (*)[VGA_FB_W])machine_fb); }

// Menu se kreslí přes celý framebuffer 320 px; u strojů s výřezem
// (SORD bez okraje) se ukáže jen jeho střed, proto se pozadí i menu
// posunou tak, aby panel menu ležel ve výřezu.
static void present_menu(void) {
    static rmenu_fb_t bg;
    unsigned x0, y0, w, h;
    viewport(&x0, &y0, &w, &h);
    memset(bg, 0, sizeof bg);
    for (unsigned y = 0; y < h; ++y)
        for (unsigned x = 0; x < w; ++x)
            bg[y][x] = to_rgb222[machine_fb[y0 + y][x0 + x]];
    rmenu_set_area(w, h);
    rmenu_draw(menu_fb, (const uint8_t (*)[VGA_FB_W])bg);
    for (unsigned y = 0; y < h; ++y)
        for (unsigned x = 0; x < w; ++x)
            out_fb[y * w + x] = rgb565[menu_fb[y][x]];
    video_cb(out_fb, w, h, w * sizeof(uint16_t));
}

static void emulate_frame(int with_input) {
    retro_kbd_begin();
    if (with_input) {
        rb_map_pad(input_state_cb);
        retro_kbd_poll_keyboard(input_state_cb);
    }
    RM->machine->read_input();
    RM->machine->run_frame();
    if (RM->end_frame) RM->end_frame();
    video_consume(&machine_fb[0][0], VGA_FB_W);
}

static void boot_machine(void) {
    const machine_iface_t *m = RM->machine;
    memset(machine_fb, 0, sizeof machine_fb);
    if (RM->before_boot) RM->before_boot();
    if (!video_init(m->video))
        log_msg(RETRO_LOG_ERROR, "video_init selhal");
    if (m->boot) m->boot();
    else m->reset(1);
    if (RM->after_boot) RM->after_boot();
    retro_audio_discard();
}

// ---------------------------------------------------------------------
// libretro API
// ---------------------------------------------------------------------
RETRO_API unsigned retro_api_version(void) { return RETRO_API_VERSION; }

RETRO_API void retro_set_environment(retro_environment_t cb) {
    env_cb = cb;

    struct retro_log_callback logging;
    if (cb(RETRO_ENVIRONMENT_GET_LOG_INTERFACE, &logging))
        log_cb = logging.log;

    bool no_game = true;        // bez obsahu naběhne ROM — na programování
    cb(RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME, &no_game);

    set_core_options();
}

RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb) { video_cb = cb; }
RETRO_API void retro_set_audio_sample(retro_audio_sample_t cb) { audio_cb = cb; }
RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio_batch_cb = cb; }
RETRO_API void retro_set_input_poll(retro_input_poll_t cb) { input_poll_cb = cb; }
RETRO_API void retro_set_input_state(retro_input_state_t cb) { input_state_cb = cb; }

RETRO_API void retro_init(void) { build_palette(); }
RETRO_API void retro_deinit(void) { game_loaded = 0; }

RETRO_API void retro_get_system_info(struct retro_system_info *info) {
    memset(info, 0, sizeof *info);
    info->library_name     = RM->library_name;
    info->library_version  = PICOM8_VERSION;
    info->valid_extensions = RM->valid_extensions;
    info->need_fullpath    = true;    // čteme sami; menu potřebuje adresář
    info->block_extract    = false;
}

RETRO_API void retro_get_system_av_info(struct retro_system_av_info *info) {
    unsigned x0, y0, w, h;
    viewport(&x0, &y0, &w, &h);
    memset(info, 0, sizeof *info);
    info->geometry.base_width   = w;
    info->geometry.base_height  = h;
    info->geometry.max_width    = VGA_FB_W;
    info->geometry.max_height   = VGA_FB_H;
    info->geometry.aspect_ratio = RM->aspect > 0.0f ? RM->aspect : 4.0f / 3.0f;
    info->timing.fps            = machine_fps();
    info->timing.sample_rate    = 31250.0;   // SN76489_SAMPLE_HZ
}

// Volba změnila frekvenci (PAL/NTSC) nebo výřez obrazu.
static void set_av_info(void) {
    struct retro_system_av_info av;
    retro_get_system_av_info(&av);
    env_cb(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO, &av);
}

RETRO_API void retro_set_controller_port_device(unsigned port, unsigned device) {
    (void)port; (void)device;
}

RETRO_API bool retro_load_game(const struct retro_game_info *game) {
    enum retro_pixel_format fmt = RETRO_PIXEL_FORMAT_RGB565;
    if (!env_cb(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &fmt)) {
        log_msg(RETRO_LOG_ERROR, "Frontend neumí RGB565");
        return false;
    }
    env_cb(RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS, (void *)rb_descriptors());

    check_options(1);
    boot_machine();

    if (game && game->path && *game->path) {
        set_dir_from_path(game->path);

        // Reset, náběh ROM a nahrání zařídí load_path().
        char err[128];
        if (!load_path(game->path, err, sizeof err)) {
            log_msg(RETRO_LOG_ERROR, "%s: %s", game->path, err);
            return false;
        }
    } else {
        set_dir_from_system();
        game_path[0] = '\0';
        if (RM->load_no_content) RM->load_no_content();
        rb_content_loaded(NULL);
    }

    // Select držený při startu po puštění menu neotevře.
    select_prev = 1;
    select_combo = 1;
    game_loaded = 1;
    return true;
}

RETRO_API bool retro_load_game_special(unsigned type,
                                       const struct retro_game_info *info,
                                       size_t num) {
    (void)type; (void)info; (void)num;
    return false;
}

RETRO_API void retro_unload_game(void) {
    rmenu_close();
    game_loaded = 0;
}

RETRO_API void retro_reset(void) {
    // Jako „Reset“ v menu picoM8: teplý reset, RAM zůstává.
    rmenu_close();
    RM->machine->reset(0);
    retro_audio_discard();
}

static unsigned menu_buttons(void) {
    unsigned b = 0;
#define PAD(id) input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_##id)
    if (PAD(UP))     b |= RMENU_UP;
    if (PAD(DOWN))   b |= RMENU_DOWN;
    if (PAD(LEFT))   b |= RMENU_LEFT;
    if (PAD(RIGHT))  b |= RMENU_RIGHT;
    if (PAD(A))      b |= RMENU_OK;
    if (PAD(B) || PAD(SELECT)) b |= RMENU_BACK;
#undef PAD
    return b;
}

enum { ACTION_KEYS = 1, ACTION_ES = 2 };
static int action_ids[4];

// Akce nahoře v menu. „Tlačítka pro tuto hru“ jen když nějaká hra běží.
static void set_menu_actions(void) {
    static const char *labels[4];
    int n = 0;
    if (game_path[0]) {
        labels[n] = "Tlačítka pro tuto hru";
        action_ids[n++] = ACTION_KEYS;
    }
    labels[n] = RM->es.action;
    action_ids[n++] = ACTION_ES;
    rmenu_set_actions(labels, n);
}

static void run_menu_frame(void) {
    switch (rmenu_input(menu_buttons())) {
    case RMENU_PICK: {
        char err[128];
        if (load_path(rmenu_picked_path(), err, sizeof err)) {
            // Příště otevřít menu tam, kde uživatel naposledy vybíral.
            snprintf(content_dir, sizeof content_dir, "%s", rmenu_current_dir());
            char msg[160];
            const char *name = strrchr(rmenu_picked_path(), '/');
            snprintf(msg, sizeof msg, "Nahráno: %s",
                     name ? name + 1 : rmenu_picked_path());
            notify(msg, 150);
            rmenu_close();
            retro_audio_discard();
        } else {
            rmenu_set_message(err);
        }
        break;
    }
    case RMENU_ACTION: {
        // Výsledky se ukazují v patičce menu — notifikace RetroArche
        // bývají vypnuté.
        int id = action_ids[rmenu_action_id()];
        if (id == ACTION_KEYS) {
            const char *name = strrchr(game_path, '/');
            char sub[1024];
            snprintf(sub, sizeof sub, "%s", name ? name + 1 : game_path);
            rb_page_begin();
            rmenu_open_page("Tlačítka pro tuto hru", sub, &rb_page);
        } else if (id == ACTION_ES) {
            char msg[160];
            int ok = retro_es_install(env_cb, &RM->es, 1, msg, sizeof msg);
            if (ok) rmenu_set_info(msg);
            else rmenu_set_message(msg);
        }
        break;
    }
    case RMENU_PAGE_DONE: {
        char msg[160];
        if (rb_page_save(msg, sizeof msg)) rmenu_set_info(msg);
        else rmenu_set_message(msg);
        break;
    }
    case RMENU_PAGE_CANCEL:
        rmenu_set_info("Bez uložení");
        break;
    case RMENU_CLOSE:
        snprintf(content_dir, sizeof content_dir, "%s", rmenu_current_dir());
        break;
    case RMENU_NONE:
    default:
        break;
    }

    if (rmenu_active()) {
        present_menu();
        size_t frames = (size_t)(31250.0 / machine_fps() + 0.5);
        if (frames > sizeof silence / sizeof silence[0] / 2)
            frames = sizeof silence / sizeof silence[0] / 2;
        if (audio_batch_cb) audio_batch_cb(silence, frames);
    } else {
        present_machine_fb();
    }
}

RETRO_API void retro_run(void) {
    if (!game_loaded) return;
    input_poll_cb();
    check_options(0);

    // Menu se otevírá až UVOLNĚNÍM samotného Selectu. Frontendy (ROCKNIX,
    // ArkOS, ...) používají Select jako modifikátor hotkeyů: Select+X,
    // Select+R1 apod. Kombinace patří frontendu, samotný Select jádru.
    int select = input_state_cb(0, RETRO_DEVICE_JOYPAD, 0,
                                RETRO_DEVICE_ID_JOYPAD_SELECT) != 0;
    if (select) {
        for (unsigned id = 0; id <= RETRO_DEVICE_ID_JOYPAD_R3; ++id) {
            if (id == RETRO_DEVICE_ID_JOYPAD_SELECT) continue;
            if (input_state_cb(0, RETRO_DEVICE_JOYPAD, 0, id)) {
                select_combo = 1;
                break;
            }
        }
        // Select, kterým se menu zavírá, nesmí po puštění menu znovu otevřít.
        if (rmenu_active()) select_combo = 1;
    }
    int select_release = !select && select_prev && !select_combo;
    if (!select) select_combo = 0;
    select_prev = select;

    if (rmenu_active()) {
        run_menu_frame();
        return;
    }
    if (select_release) {
        set_menu_actions();
        rmenu_open(RM->menu_title, content_dir, RM->content_ext);
        run_menu_frame();
        return;
    }

    emulate_frame(1);
    present_machine_fb();

    const int16_t *samples;
    size_t frames;
    retro_audio_take(&samples, &frames);
    while (frames && audio_batch_cb) {
        size_t done = audio_batch_cb(samples, frames);
        if (!done) break;
        samples += done * 2;
        frames -= done;
    }
}

RETRO_API size_t retro_serialize_size(void) { return RM->state_size(); }

RETRO_API bool retro_serialize(void *data, size_t size) {
    return RM->state_save(data, size) != 0;
}

RETRO_API bool retro_unserialize(const void *data, size_t size) {
    if (!RM->state_load(data, size)) return false;
    rmenu_close();
    retro_audio_discard();
    return true;
}

RETRO_API void retro_cheat_reset(void) {}
RETRO_API void retro_cheat_set(unsigned index, bool enabled, const char *code) {
    (void)index; (void)enabled; (void)code;
}

RETRO_API unsigned retro_get_region(void) { return RETRO_REGION_PAL; }

RETRO_API void *retro_get_memory_data(unsigned id) {
    return id == RETRO_MEMORY_SYSTEM_RAM ? machine_ram : NULL;
}

RETRO_API size_t retro_get_memory_size(unsigned id) {
    return id == RETRO_MEMORY_SYSTEM_RAM ? MACHINE_RAM_SIZE : 0;
}
