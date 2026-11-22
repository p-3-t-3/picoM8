// mz800_menu.c — Sharp MZ-800 setup and runtime menu.
// Setup choice: rear switch SW1 (MZ-800 / MZ-700), remembered on SD and
// applied with "Použít změny" (reset). The cassette goes in at once.
#include "mz800.h"
#include "../../platform/menu.h"
#include "../../platform/settings.h"
#include "../../platform/sd_files.h"
#include "../../platform/vga.h"

#include <stdio.h>
#include <string.h>

#define SW1_SETTING "mz800.sw1"
#define TURBO_SETTING "mz800.turbo"
#define TAPE_DIR    "/mz800/tapes"
#define TAPE_EXT    "mzf,m12"

enum { ITEM_SW1 = 0, ITEM_APPLY, ITEM_TAPE, ITEM_TURBO };

static const char *const sw1_names[2] = { "MZ-800", "MZ-700" };
static int pending_sw1;

static int remembered_sw1(void) {
    char value[8];
    return picom8_setting_get(SW1_SETTING, value, sizeof value) &&
           !strcmp(value, "700");
}

static void remember_sw1(int mz700) {
    picom8_setting_set(SW1_SETTING, mz700 ? "700" : "800");
}

// "0" real time, "1" fast run, "2" instant; missing = instant.
static int remembered_tape_mode(void) {
    char value[4];
    if (!picom8_setting_get(TURBO_SETTING, value, sizeof value)) return MZ800_TAPE_INSTANT;
    return value[0] >= '0' && value[0] <= '2' ? value[0] - '0' : MZ800_TAPE_INSTANT;
}

static void sw1_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    snprintf(line, size, "%s", index ? "MZ-700 (kompatibilní režim)"
                                     : "MZ-800 (nativní režim)");
}

// Returns 0 or 1, or MENU_NONE after Esc.
static int choose_sw1(const char *title, int current) {
    return menu_select_list(title, "SW1", 2, current, sw1_row, NULL,
                            MENU_FLAG_CANCEL);
}

int mz800_menu_prepare(void) {
    vga_menu_view(1);
    menu_set_subtitle("Sharp MZ-800");
    if (!mz800_alloc_vram()) {
        menu_message("Málo RAM pro obraz:", "VRAM 16 kB");
        return 0;
    }
    int sw1 = choose_sw1("MZ-800 nastavení", remembered_sw1());
    if (sw1 < 0) {
        mz800_release_vram();
        return 0;
    }
    mz800_set_sw1_mz700(sw1);
    remember_sw1(sw1);
    mz800_set_tape_mode(remembered_tape_mode());
    mz800_tape_eject();
    vga_set_window(0, 0, VGA_FB_W, VGA_FB_H, VGA_DEFAULT_SCALE);
    vga_menu_view(0);
    return 1;
}

// --- cassette ---------------------------------------------------------
static void tape_row(int index, char *line, size_t size, void *ctx) {
    int first = *(const int *)ctx;
    if (first && index == 0) {
        snprintf(line, size, "-- vyjmout kazetu");
        return;
    }
    const sd_file_entry_t *entry = sd_file_browser_get(index - first);
    snprintf(line, size, "SD %-26.26s %7lu B", entry ? entry->name : "?",
             (unsigned long)(entry ? entry->size : 0));
}

static machine_menu_result_t choose_tape(void) {
    if (!sd_file_browser_scan(TAPE_DIR, TAPE_EXT))
        menu_set_subtitle(sd_card_last_error());
    int first = mz800_tape_inserted() ? 1 : 0;
    int count = sd_file_browser_count();
    if (count + first == 0) {
        menu_message("Žádná kazeta v " TAPE_DIR ":", sd_card_last_error());
        sd_file_browser_release();
        return MACHINE_MENU_STAY;
    }
    int current = 0;
    for (int i = 0; i < count; ++i) {
        const sd_file_entry_t *entry = sd_file_browser_get(i);
        if (entry && !sd_name_compare(entry->path, mz800_tape_path())) {
            current = i + first;
            break;
        }
    }
    int selected = menu_select_list("Výběr kazety", "MZF", count + first, current,
                                    tape_row, &first, MENU_FLAG_CANCEL);
    machine_menu_result_t result = MACHINE_MENU_STAY;
    if (selected >= 0) {
        const sd_file_entry_t *entry =
            selected >= first ? sd_file_browser_get(selected - first) : NULL;
        if (entry && !sd_file_entry_usable(entry)) {
            menu_message("Kazetu nelze vybrat:", sd_file_entry_error(entry));
        } else if (!entry) {
            mz800_tape_eject();
        } else {
            const char *error = mz800_tape_insert(entry->path);
            if (error) menu_message("Kazetu nelze vložit:", error);
            else result = MACHINE_MENU_RESUME;
        }
    }
    sd_file_browser_release();
    return result;
}

// --- runtime menu -----------------------------------------------------
static const char *detail_sw1(void) { return sw1_names[pending_sw1]; }

static const char *detail_apply(void) {
    return pending_sw1 != mz800_sw1_mz700() ? "s resetem" : "beze změn";
}

static const char *detail_tape(void) {
    static char detail[30];
    if (!mz800_tape_inserted()) return mz800_tape_name();
    snprintf(detail, sizeof detail, "%-23.23s %3d%%", mz800_tape_name(),
             mz800_tape_progress_percent());
    return detail;
}

static const char *detail_turbo(void) {
    switch (mz800_tape_mode()) {
    case MZ800_TAPE_INSTANT: return "okamžité";
    case MZ800_TAPE_FAST: return "zrychlený běh";
    default: return "vypnuto";
    }
}

static const machine_menu_item_t items[] = {
    [ITEM_SW1]   = { "Režim (SW1)", detail_sw1, NULL },
    [ITEM_APPLY] = { "Použít změny", detail_apply, NULL },
    [ITEM_TAPE]  = { "Kazeta", detail_tape, NULL },
    [ITEM_TURBO] = { "Turbo kazety", detail_turbo, NULL },
};

static void menu_open(void) { pending_sw1 = mz800_sw1_mz700(); }

static machine_menu_result_t menu_select(int index) {
    switch (index) {
    case ITEM_SW1: {
        int sw1 = choose_sw1("Přepínač SW1", pending_sw1);
        if (sw1 >= 0) pending_sw1 = sw1;
        break;
    }
    case ITEM_APPLY:
        if (pending_sw1 == mz800_sw1_mz700()) return MACHINE_MENU_RESUME;
        mz800_set_sw1_mz700(pending_sw1);
        remember_sw1(pending_sw1);
        mz800_bus_reset(1);
        return MACHINE_MENU_RESUME;
    case ITEM_TAPE:
        return choose_tape();
    case ITEM_TURBO:
    {
        // okamžité -> zrychlený běh -> vypnuto -> okamžité
        int mode = mz800_tape_mode() == MZ800_TAPE_REAL ? MZ800_TAPE_INSTANT
                                                         : mz800_tape_mode() - 1;
        char value[2] = { (char)('0' + mode), 0 };
        mz800_set_tape_mode(mode);
        picom8_setting_set(TURBO_SETTING, value);
    }
        break;
    }
    return MACHINE_MENU_STAY;
}

const machine_menu_t mz800_menu = {
    .items = items,
    .count = (int)(sizeof items / sizeof items[0]),
    .open = menu_open,
    .select = menu_select,
    .cancel = NULL,
};
