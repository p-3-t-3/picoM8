// sd_pick.c — shared SD file picker (see sd_pick.h).
#include "sd_pick.h"
#include "menu.h"

#include <stdio.h>

static void pick_row(int index, char *line, size_t size, void *context) {
    const sd_pick_t *p = (const sd_pick_t *)context;
    if (index < p->fixed_count) {
        snprintf(line, size, "%s", p->fixed[index]);
        return;
    }
    const sd_file_entry_t *entry = sd_file_browser_get(index - p->fixed_count);
    sd_pick_row(line, size, entry, sd_file_entry_usable(entry));
}

int sd_pick_file(const sd_pick_t *p, char *path, size_t path_size) {
    if (path_size) path[0] = '\0';
    int fixed = p->fixed ? p->fixed_count : 0;
    sd_pick_t view = *p;
    view.fixed_count = fixed;

    // Without a card or folder the fixed rows stay; the reason goes to the
    // subtitle.
    int scanned = sd_file_browser_scan(p->dir, p->ext);
    int count = scanned ? sd_file_browser_count() : 0;
    if (!scanned) menu_set_subtitle(sd_card_last_error());
    if (count + fixed == 0) {
        menu_message(p->empty_title ? p->empty_title : "Žádný soubor:",
                     scanned ? p->dir : sd_card_last_error());
        sd_file_browser_release();
        return SD_PICK_NONE;
    }

    int row = p->default_row >= 0 && p->default_row < count + fixed ? p->default_row : 0;
    for (int i = 0; i < count && p->current && p->current[0]; ++i) {
        const sd_file_entry_t *entry = sd_file_browser_get(i);
        if (entry && sd_name_compare(entry->path, p->current) == 0) {
            row = i + fixed;
            break;
        }
    }

    int selected = menu_select_list(p->title, p->unit, count + fixed, row, pick_row,
                                    &view, MENU_FLAG_CANCEL);
    int result;
    if (selected < 0) {
        result = SD_PICK_CANCEL;
    } else if (selected < fixed) {
        result = SD_PICK_FIXED(selected);
    } else {
        const sd_file_entry_t *entry = sd_file_browser_get(selected - fixed);
        if (!sd_file_entry_usable(entry)) {
            menu_message(p->error_title ? p->error_title : "Soubor nelze vybrat:",
                         sd_file_entry_error(entry));
            result = SD_PICK_NONE;
        } else {
            snprintf(path, path_size, "%s", entry->path);
            result = SD_PICK_FILE;
        }
    }
    sd_file_browser_release();
    return result;
}
