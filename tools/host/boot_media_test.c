#include "../../src/platform/boot_media.h"
#include "../../src/platform/menu.h"
#include "../../src/platform/settings.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static sd_file_entry_t files[64];
static int file_count, scan_ok, choice, fail_load;
static int menus, messages, releases, loads, defaults, menu_count;
static unsigned seen_flags;
static char loaded_path[SD_FILE_PATH_MAX], active[SD_FILE_PATH_MAX], bad_row[128];

static int scan(void) { return scan_ok; }
static int count(void) { return file_count; }
static const sd_file_entry_t *entry(int i) {
    return i >= 0 && i < file_count ? &files[i] : NULL;
}
static void release(void) {
    ++releases;
    memset(files, 0, sizeof files); // Selected paths must not alias browser storage.
}
static const char *active_path(void) { return active; }
static int load(const char *path) {
    assert(releases == 1);
    ++loads;
    snprintf(loaded_path, sizeof loaded_path, "%s", path);
    return !path[0] || !fail_load;
}
static const char *error(void) { return "read failed"; }
int sd_file_entry_usable(const sd_file_entry_t *e) { return e && !e->flags; }
const char *sd_file_entry_error(const sd_file_entry_t *e) {
    return e ? "filename too long" : "invalid entry";
}
int sd_name_compare(const char *a, const char *b) { return strcasecmp(a, b); }
const char *sd_base_name(const char *path) {
    const char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}
void menu_set_subtitle(const char *text) { (void)text; }
void menu_message(const char *title, const char *detail) {
    assert(title && detail);
    ++messages;
}
void menu_notice(const char *title, const char *detail) { assert(title && detail); }
int menu_select_list(const char *title, const char *unit, int n, int current,
                     menu_row_fn row, void *ctx, unsigned flags) {
    assert(title && unit && current >= 0 && current < n);
    ++menus;
    defaults = current;
    menu_count = n;
    seen_flags = flags;
    row(n - 1, bad_row, sizeof bad_row, ctx);
    return choice == -2 ? current : choice;
}

static boot_media_t media(void) {
    boot_media_t m = {
        .title = "BIOS", .unit = "BIOS", .builtin_label = "fallback",
        .default_name = "bios.rom", .error_title = "Cannot load",
        .empty_message = "C-BIOS requires a cartridge",
        .min_size = 32768, .max_size = 32768,
        .scan = scan, .count = count, .entry = entry, .release = release,
        .active_path = active_path, .load = load, .last_error = error,
    };
    return m;
}
static void reset(void) {
    memset(files, 0, sizeof files);
    file_count = menus = messages = releases = loads = fail_load = 0;
    defaults = menu_count = 0;
    scan_ok = 1;
    choice = -2;
    seen_flags = 0;
    active[0] = loaded_path[0] = bad_row[0] = '\0';
}
static void add(const char *name, uint32_t size, uint8_t flags) {
    sd_file_entry_t *e = &files[file_count++];
    snprintf(e->name, sizeof e->name, "%s", name);
    snprintf(e->path, sizeof e->path, "/roms/%s", name);
    e->size = size;
    e->flags = flags;
}

int main(void) {
    boot_media_t m = media();
    reset();
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1);
    assert(!menus && loads == 1 && !loaded_path[0]);
    reset(); scan_ok = 0; add("stale.rom", 32768, 0);
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1 && !menus);
    reset(); add("wrong.rom", 8192, 0); add("long.rom", 32768, 1);
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1 && !menus);
    reset(); add("alternate.rom", 32768, 0); add("bios.rom", 32768, 0);
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1);
    assert(defaults == 2 && !strcmp(loaded_path, "/roms/bios.rom"));
    reset(); add("wrong.rom", 1, 0); add("alternate.rom", 32768, 0);
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1 && defaults == 2);
    reset(); add("bios.rom", 32768, 0); choice = 0;
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1 && !loaded_path[0]);
    reset(); add("a.rom", 32768, 0); add("b.rom", 32768, 0);
    snprintf(active, sizeof active, "/roms/b.rom");
    assert(boot_media_choose(&m, MENU_FLAG_CANCEL, 0) == 1 && defaults == 2);
    reset(); add("bios.rom", 32768, 0); choice = MENU_NONE;
    assert(boot_media_choose(&m, MENU_FLAG_CANCEL, 0) == -1 && !loads && releases == 1);
    reset(); add("bios.rom", 32768, 0); fail_load = 1;
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1);
    assert(messages == 1 && loads == 2 && !loaded_path[0]);
    reset(); add("bios.rom", 32768, 0); fail_load = 1; choice = 1;
    assert(boot_media_choose(&m, MENU_FLAG_CANCEL, 0) == 0 && loads == 1);
    reset(); add("bios.rom", 32768, 0); add("wrong.rom", 1, 0); choice = 2;
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1);
    assert(strstr(bad_row, "SD!") && messages == 1 && !loaded_path[0]);
    // A remembered choice wins over default_name at startup and is stored on load.
    m.setting_key = "test.bios";
    char value[SD_FILE_PATH_MAX];
    picom8_setting_set("test.bios", "/roms/alternate.rom");
    reset(); add("alternate.rom", 32768, 0); add("bios.rom", 32768, 0);
    assert(boot_media_choose(&m, MENU_FLAG_CANCEL, 1) == 1 && defaults == 1);
    picom8_setting_set("test.bios", "");
    reset(); add("bios.rom", 32768, 0);
    assert(boot_media_choose(&m, MENU_FLAG_CANCEL, 1) == 1 && defaults == 0);
    reset(); add("bios.rom", 32768, 0); choice = 1;
    assert(boot_media_choose(&m, MENU_FLAG_CANCEL, 1) == 1);
    assert(picom8_setting_get("test.bios", value, sizeof value) && !strcmp(value, "/roms/bios.rom"));
    reset(); add("bios.rom", 32768, 0); choice = MENU_NONE;
    assert(boot_media_choose(&m, MENU_FLAG_CANCEL, 1) == -1);
    assert(picom8_setting_get("test.bios", value, sizeof value) && !strcmp(value, "/roms/bios.rom"));
    // Runtime pick only records the path; load applies and remembers it.
    reset(); add("a.rom", 32768, 0); add("b.rom", 32768, 0); choice = 1;
    assert(boot_media_pick(&m, "/roms/b.rom", value, sizeof value) == 1);
    assert(defaults == 2 && !loads && releases == 1 && !strcmp(value, "/roms/a.rom"));
    reset(); add("bad.rom", 1, 0); choice = 1;
    assert(boot_media_pick(&m, "", value, sizeof value) == 0 && messages == 1 && !loads);
    reset(); releases = 1;
    assert(boot_media_load(&m, "/roms/a.rom") == 1 && loads == 1);
    assert(picom8_setting_get("test.bios", value, sizeof value) && !strcmp(value, "/roms/a.rom"));
    reset(); releases = 1; fail_load = 1;
    assert(boot_media_load(&m, "/roms/b.rom") == 0 && messages == 1);
    assert(picom8_setting_get("test.bios", value, sizeof value) && !strcmp(value, "/roms/a.rom"));
    m.setting_key = NULL;
    // C-BIOS cartridge policy: no empty option, only usable media can autoboot.
    m.builtin_label = NULL; m.default_name = NULL;
    m.min_size = 8192; m.max_size = 1048576;
    reset();
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT | MENU_FLAG_CANCEL, 1) == -1);
    assert(messages == 1 && !menus && !loads);
    reset(); add("empty.rom", 0, 0); add("large.rom", 2097152, 0);
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == -1 && !loads);
    reset(); add("empty.rom", 0, 0); add("game.rom", 16384, 0);
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT | MENU_FLAG_CANCEL, 1) == 1);
    assert(menu_count == 2 && defaults == 1 && (seen_flags & MENU_FLAG_CANCEL));
    assert(!strcmp(loaded_path, "/roms/game.rom"));
    reset(); add("game.rom", 16384, 0); choice = MENU_NONE;
    assert(boot_media_choose(&m, MENU_FLAG_CANCEL, 1) == -1 && !loads);
    reset(); add("game.rom", 16384, 0); fail_load = 1;
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 0 && loads == 1);
    // SORD BASIC-F stays the safe default with SD cartridges present.
    m.builtin_label = "BASIC-F"; m.min_size = 1; m.max_size = 57344;
    reset(); add("game.rom", 16384, 0);
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1 && defaults == 0);
    reset(); add("game.rom", 16384, 0); choice = 1; fail_load = 1;
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1 && loads == 2);
    reset();
    for (int i = 0; i < 40; ++i) {
        char name[32]; snprintf(name, sizeof name, "game%02d.rom", i);
        add(name, 16384, 0);
    }
    choice = 40;
    assert(boot_media_choose(&m, MENU_FLAG_AUTOBOOT, 1) == 1 && menu_count == 41);
    assert(!strcmp(loaded_path, "/roms/game39.rom"));
    puts("PASS: boot-media defaults, remembered choices, pick/load, fallbacks, validation, paths, required cartridges and cancellation");
}
