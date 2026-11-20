// Start a runtime menu PMD 85 (Core 1): výběr monitoru, ROM modulu
// a kazety ze SD. Monitor a modul se jako u Ondry sbírají a platí až po
// „Použít změny“; kazeta se jako u Ondry vloží hned. Restart picoM8
// dodává sdílené menu, takže tu není.
#include "pmd85.h"
#include "pmd85_storage.h"
#include "pmd85_tape.h"
#include "../../platform/menu.h"
#include "../../platform/settings.h"

#include <stdio.h>
#include <stdlib.h>

static void model_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    const pmd85_variant_t *variant = pmd85_variant_get((pmd85_variant_id_t)index);
    snprintf(line, size, "%s", variant->name);
}

static int choose_model(pmd85_variant_id_t selected) {
    return menu_select_list("PMD 85 model", "Model", PMD85_VARIANT_COUNT,
                            (int)selected, model_row, NULL, MENU_FLAG_CANCEL);
}

#define MODEL_SETTING "pmd85.model"

static void remember_model(void) {
    char value[8];
    snprintf(value, sizeof value, "%d", (int)pmd85_current_variant()->id);
    picom8_setting_set(MODEL_SETTING, value);
}

int pmd85_menu_prepare(void) {
    int selected = (int)pmd85_current_variant()->id;
    char saved[8];
    if (picom8_setting_get(MODEL_SETTING, saved, sizeof saved) && saved[0]) {
        int model = atoi(saved);
        if (model >= 0 && model < PMD85_VARIANT_COUNT) selected = model;
    }
    for (;;) {
        selected = choose_model((pmd85_variant_id_t)selected);
        if (selected < 0) return 0;
        pmd85_variant_id_t previous = pmd85_current_variant()->id;
        pmd85_select_variant((pmd85_variant_id_t)selected);
        if (!pmd85_storage_load_boot_assets()) {
            pmd85_select_variant(previous);
            menu_message("Médium PMD 85 nelze načíst:", pmd85_storage_last_error());
            continue;
        }
        if (pmd85_storage_last_error()[0])
            menu_message("ROM modul nelze načíst:", pmd85_storage_last_error());
        remember_model();
        return 1;
    }
}

enum {
    ITEM_MODEL = 0,
    ITEM_MONITOR,
    ITEM_MODULE,
    ITEM_APPLY,
    ITEM_TAPE,
    ITEM_SCREEN
};

// Rozpracovaný stav monitoru a modulu; prázdná cesta = vestavěný monitor
// / bez modulu. Kazeta rozpracovaný stav nemá.
static char pending_path[PMD85_MEDIA_TAPE][SD_FILE_PATH_MAX];
static pmd85_variant_id_t pending_model;

static void copy_text(char *dst, size_t dst_size, const char *src) {
    snprintf(dst, dst_size, "%s", src ? src : "");
}

static int pending_changed(pmd85_media_t media) {
    return sd_name_compare(pending_path[media],
                           pmd85_storage_path(media)) != 0;
}

// ---------------------------------------------------------------------
// Výběr souboru
// ---------------------------------------------------------------------
typedef struct {
    pmd85_media_t media;
    const char *first;              // řádek 0 bez souboru, NULL = není
} media_view_t;

static void media_row(int index, char *line, size_t line_size, void *ctx) {
    const media_view_t *view = (const media_view_t *)ctx;
    if (view->first) {
        if (index == 0) {
            snprintf(line, line_size, "%s", view->first);
            return;
        }
        --index;
    }
    const sd_file_entry_t *entry = pmd85_storage_entry(view->media, index);
    snprintf(line, line_size, "SD %-26.26s %7lu B",
             entry ? entry->name : "?",
             (unsigned long)(entry ? entry->size : 0));
}

// Seznam souborů s volitelným prvním řádkem bez souboru. Vrátí 0 po Esc,
// jinak 1 a vybranou cestu v path (prázdná = první řádek).
static int pick_media(pmd85_media_t media, const char *title,
                      const char *unit, const char *first,
                      const char *current, char *path, size_t path_size) {
    // Bez karty nebo adresáře zůstane v seznamu aspoň první řádek a důvod
    // se ukáže v podnadpisu.
    if (!pmd85_storage_scan(media))
        menu_set_subtitle(pmd85_storage_last_error());

    int offset = first ? 1 : 0;
    int count = pmd85_storage_count(media);
    if (count + offset == 0) {
        menu_message("Žádný soubor:", pmd85_storage_last_error());
        pmd85_storage_release(media);
        return 0;
    }

    int selected_row = 0;
    for (int i = 0; i < count && current && current[0]; ++i) {
        const sd_file_entry_t *entry = pmd85_storage_entry(media, i);
        if (entry && sd_name_compare(entry->path, current) == 0) {
            selected_row = i + offset;
            break;
        }
    }

    media_view_t view = { media, first };
    int selected = menu_select_list(title, unit, count + offset, selected_row,
                                    media_row, &view, MENU_FLAG_CANCEL);
    int picked = selected >= 0;
    if (picked) {
        const sd_file_entry_t *entry =
            pmd85_storage_entry(media, selected - offset);
        if (entry && !sd_file_entry_usable(entry)) {
            menu_message("Soubor nelze vybrat:",
                         sd_file_entry_error(entry));
            pmd85_storage_release(media);
            return 0;
        }
        copy_text(path, path_size, (selected < offset || !entry)
                                   ? "" : entry->path);
    }
    pmd85_storage_release(media);
    return picked;
}

static void choose_media(pmd85_media_t media, const char *title,
                         const char *unit, const char *first) {
    char path[SD_FILE_PATH_MAX];
    if (pick_media(media, title, unit, first, pending_path[media],
                   path, sizeof path))
        copy_text(pending_path[media], SD_FILE_PATH_MAX, path);
}

static machine_menu_result_t choose_tape(void) {
    char path[SD_FILE_PATH_MAX];
    const char *first = pmd85_tape_inserted() ? "-- vyjmout kazetu" : NULL;
    if (!pick_media(PMD85_MEDIA_TAPE, "Výběr kazety", "Páska", first,
                    pmd85_storage_path(PMD85_MEDIA_TAPE), path, sizeof path))
        return MACHINE_MENU_STAY;

    if (!pmd85_storage_load(PMD85_MEDIA_TAPE, path)) {
        menu_message("Kazetu nelze vložit:", pmd85_storage_last_error());
        return MACHINE_MENU_STAY;
    }
    return MACHINE_MENU_RESUME;
}

// ---------------------------------------------------------------------
// Runtime menu
// ---------------------------------------------------------------------
static const char *detail_pending(pmd85_media_t media, const char *empty) {
    return pending_path[media][0] ? sd_base_name(pending_path[media]) : empty;
}

static const char *detail_monitor(void) {
    return detail_pending(PMD85_MEDIA_MONITOR,
                          pending_model == PMD85_VARIANT_1 ? "vestavěný MONIT 1" : "chybí ROM");
}

static const char *detail_model(void) { return pmd85_variant_get(pending_model)->name; }

static const char *detail_module(void) {
    return detail_pending(PMD85_MEDIA_MODULE, "žádný");
}

static const char *detail_tape(void) {
    static char detail[30];
    if (!pmd85_tape_inserted()) return pmd85_storage_name(PMD85_MEDIA_TAPE);
    snprintf(detail, sizeof detail, "%-23.23s %3d%%",
             pmd85_storage_name(PMD85_MEDIA_TAPE),
             pmd85_tape_progress_percent());
    return detail;
}

// „Monitor“ je u PMD 85 ROM monitoru, obrazovka je proto „Obraz“.
static const char *detail_screen(void) {
    return pmd85_video_mode_name(pmd85_video_mode_get());
}

static uint8_t swatch_screen(void) {
    return pmd85_video_mode_swatch(pmd85_video_mode_get());
}

static const char *detail_apply(void) {
    if (pending_model != pmd85_current_variant()->id) return "s resetem";
    if (pending_changed(PMD85_MEDIA_MONITOR)) return "s resetem";
    if (pending_changed(PMD85_MEDIA_MODULE)) return "bez resetu";
    return "beze změn";
}

static const machine_menu_item_t items[] = {
    [ITEM_MODEL]   = { "Model", detail_model, NULL },
    [ITEM_MONITOR] = { "Monitor", detail_monitor, NULL },
    [ITEM_MODULE]  = { "ROM modul", detail_module, NULL },
    [ITEM_APPLY]   = { "Použít změny", detail_apply, NULL },
    [ITEM_TAPE]    = { "Kazeta", detail_tape, NULL },
    [ITEM_SCREEN]  = { "Obraz", detail_screen, swatch_screen },
};

static void menu_open(void) {
    pending_model = pmd85_current_variant()->id;
    for (int m = 0; m < PMD85_MEDIA_TAPE; ++m)
        copy_text(pending_path[m], SD_FILE_PATH_MAX,
                  pmd85_storage_path((pmd85_media_t)m));
}

// Monitor je od resetu vidět na adrese 0, proto jeho výměna znamená
// obnovení stavu po zapnutí. Modul se čte přes port až na povel monitoru, takže se
// dá vyměnit za běhu.
static machine_menu_result_t apply_changes(void) {
    int model_changed = pending_model != pmd85_current_variant()->id;
    int monitor_changed = pending_changed(PMD85_MEDIA_MONITOR);
    int module_changed = pending_changed(PMD85_MEDIA_MODULE);
    int reset_needed = model_changed;

    if (model_changed) {
        if (!pmd85_storage_load_model(pending_model)) {
            menu_message("Médium PMD 85 nelze načíst:", pmd85_storage_last_error());
            return MACHINE_MENU_STAY;
        }
        if (pmd85_storage_last_error()[0])
            menu_message("ROM modul nelze načíst:", pmd85_storage_last_error());
        remember_model();
        const pmd85_variant_t *variant = pmd85_current_variant();
        char path[SD_FILE_PATH_MAX];
        sd_join_path(path, sizeof path, PMD85_SD_ROM_DIR, variant->monitor_file);
        monitor_changed = sd_name_compare(path, pending_path[PMD85_MEDIA_MONITOR]) != 0 &&
                          pending_changed(PMD85_MEDIA_MONITOR);
        sd_join_path(path, sizeof path, PMD85_SD_MODULE_DIR, variant->module_file);
        module_changed = sd_name_compare(path, pending_path[PMD85_MEDIA_MODULE]) != 0 &&
                         pending_changed(PMD85_MEDIA_MODULE);
    }

    if (monitor_changed) {
        if (!pmd85_storage_load(PMD85_MEDIA_MONITOR,
                                pending_path[PMD85_MEDIA_MONITOR])) {
            menu_message("Monitor nelze načíst:", pmd85_storage_last_error());
            menu_open();
            return reset_needed ? MACHINE_MENU_RESET : MACHINE_MENU_STAY;
        }
        reset_needed = 1;
    }
    if (module_changed) {
        if (!pmd85_storage_load(PMD85_MEDIA_MODULE,
                                pending_path[PMD85_MEDIA_MODULE])) {
            menu_message("ROM modul nelze načíst:",
                         pmd85_storage_last_error());
            menu_open();
            return reset_needed ? MACHINE_MENU_RESET : MACHINE_MENU_STAY;
        }
    }

    // The common menu hands RESET back to the CPU core, including model changes.
    return reset_needed ? MACHINE_MENU_RESET : MACHINE_MENU_RESUME;
}

static machine_menu_result_t menu_select(int index) {
    switch (index) {
    case ITEM_MODEL: {
        int selected = choose_model(pending_model);
        if (selected >= 0 && selected != (int)pending_model) {
            pending_model = (pmd85_variant_id_t)selected;
            const pmd85_variant_t *variant = pmd85_variant_get(pending_model);
            sd_join_path(pending_path[PMD85_MEDIA_MONITOR], SD_FILE_PATH_MAX,
                          PMD85_SD_ROM_DIR, variant->monitor_file);
            sd_join_path(pending_path[PMD85_MEDIA_MODULE], SD_FILE_PATH_MAX,
                          PMD85_SD_MODULE_DIR, variant->module_file);
        }
        return MACHINE_MENU_STAY;
    }
    case ITEM_MONITOR:
        choose_media(PMD85_MEDIA_MONITOR, "Výběr monitoru", "ROM",
                     pending_model == PMD85_VARIANT_1 ? "IN vestavěný MONIT 1" : NULL);
        return MACHINE_MENU_STAY;
    case ITEM_MODULE:
        choose_media(PMD85_MEDIA_MODULE, "Výběr ROM modulu", "Modul",
                     "-- bez modulu");
        return MACHINE_MENU_STAY;
    case ITEM_TAPE:
        return choose_tape();
    case ITEM_SCREEN:
        pmd85_video_mode_set((pmd85_video_mode_get() + 1) %
                             PMD85_VIDEO_MODE_COUNT);
        return MACHINE_MENU_STAY;
    case ITEM_APPLY:
        return apply_changes();
    default:
        return MACHINE_MENU_STAY;
    }
}

const machine_menu_t pmd85_menu = {
    .items = items,
    .count = (int)(sizeof items / sizeof items[0]),
    .open = menu_open,
    .select = menu_select,
    .cancel = NULL,
};
