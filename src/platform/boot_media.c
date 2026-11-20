#include "boot_media.h"
#include "menu.h"
#include "settings.h"

#include <stdio.h>

static int usable(const boot_media_t *m, const sd_file_entry_t *e) {
    return sd_file_entry_usable(e) && e->size >= m->min_size && e->size <= m->max_size;
}

static void media_row(int index, char *line, size_t size, void *context) {
    const boot_media_t *m = (const boot_media_t *)context;
    if (m->builtin_label && index == 0) {
        snprintf(line, size, "IN %s", m->builtin_label);
        return;
    }
    const sd_file_entry_t *e = m->entry(index - (m->builtin_label != NULL));
    snprintf(line, size, "SD%c %-26.26s %7lu B", usable(m, e) ? ' ' : '!',
             e ? e->name : "?", (unsigned long)(e ? e->size : 0));
}

static int failed(const boot_media_t *m, const char *error, int startup) {
    menu_message(m->error_title, error);
    return startup && m->builtin_label ? m->load("") : 0;
}

static void remember(const boot_media_t *m, const char *path) {
    if (m->setting_key) picom8_setting_set(m->setting_key, path);
}

int boot_media_choose(const boot_media_t *m, unsigned flags, int startup) {
    int scanned = m->scan();
    int count = scanned ? m->count() : 0;
    int fixed = m->builtin_label != NULL;
    int first_valid = -1, preferred = -1, active = -1, remembered = -1;
    const char *path = m->active_path();
    char saved[SD_FILE_PATH_MAX] = "";
    int has_saved = startup && m->setting_key &&
                    picom8_setting_get(m->setting_key, saved, sizeof saved);
    if (has_saved && !saved[0] && fixed) remembered = 0;
    for (int i = 0; i < count; ++i) {
        const sd_file_entry_t *e = m->entry(i);
        if (!usable(m, e)) continue;
        if (first_valid < 0) first_valid = i + fixed;
        if (m->default_name && sd_name_compare(sd_base_name(e->path), m->default_name) == 0)
            preferred = i + fixed;
        if (path && path[0] && sd_name_compare(e->path, path) == 0)
            active = i + fixed;
        if (saved[0] && sd_name_compare(e->path, saved) == 0)
            remembered = i + fixed;
    }
    if ((startup || !fixed) && first_valid < 0) {
        m->release();
        if (fixed) return m->load("");
        menu_message(m->empty_message, "Vyberte jiný počítač nebo doplňte SD kartu.");
        return -1;
    }
    if (!scanned) menu_set_subtitle(m->last_error());
    int current = active >= 0 ? active : (fixed ? 0 : first_valid);
    if (startup && m->default_name)
        current = preferred >= 0 ? preferred : first_valid;
    if (remembered >= 0) current = remembered;
    int selected = menu_select_list(m->title, m->unit, count + fixed, current,
                                    media_row, (void *)m, flags);
    char selected_path[SD_FILE_PATH_MAX] = "";
    if (selected < 0) {
        m->release();
        return -1;
    }
    if (selected >= fixed) {
        const sd_file_entry_t *e = m->entry(selected - fixed);
        if (!usable(m, e)) {
            const char *error = sd_file_entry_usable(e) ? "Nepodporovaná velikost obrazu" :
                                                        sd_file_entry_error(e);
            // Release can invalidate entry-backed error strings: report first.
            menu_message(m->error_title, error);
            m->release();
            return startup && fixed ? m->load("") : 0;
        }
        snprintf(selected_path, sizeof selected_path, "%s", e->path);
    }
    m->release();
    if (selected_path[0]) menu_notice("Nahrávám obraz:", sd_base_name(selected_path));
    if (!m->load(selected_path)) return failed(m, m->last_error(), startup);
    remember(m, selected_path);
    return 1;
}

int boot_media_pick(const boot_media_t *m, const char *current,
                    char *path, size_t path_size) {
    int scanned = m->scan();
    int count = scanned ? m->count() : 0;
    int fixed = m->builtin_label != NULL;
    if (!count && !fixed) {
        m->release();
        menu_message(m->empty_message ? m->empty_message : m->error_title,
                     scanned ? "Na SD kartě není žádný obraz." : m->last_error());
        return -1;
    }
    if (!scanned) menu_set_subtitle(m->last_error());
    int row = 0;
    for (int i = 0; i < count && current && current[0]; ++i) {
        const sd_file_entry_t *e = m->entry(i);
        if (e && sd_name_compare(e->path, current) == 0) { row = i + fixed; break; }
    }
    int selected = menu_select_list(m->title, m->unit, count + fixed, row,
                                    media_row, (void *)m, MENU_FLAG_CANCEL);
    int result = selected >= 0 ? 1 : -1;
    if (path_size) path[0] = 0;
    if (selected >= fixed) {
        const sd_file_entry_t *e = m->entry(selected - fixed);
        if (!usable(m, e)) {
            menu_message(m->error_title, sd_file_entry_usable(e)
                         ? "Nepodporovaná velikost obrazu" : sd_file_entry_error(e));
            result = 0;
        } else {
            snprintf(path, path_size, "%s", e->path);
        }
    }
    m->release();
    return result;
}

int boot_media_load(const boot_media_t *m, const char *path) {
    if (!path) path = "";
    if (path[0]) menu_notice("Nahrávám obraz:", sd_base_name(path));
    if (!m->load(path)) {
        menu_message(m->error_title, m->last_error());
        return 0;
    }
    remember(m, path);
    return 1;
}
