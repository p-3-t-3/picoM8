// =====================================================================
// retro_menu.c — výběr souboru pro libretro jádro picoM8.
// ---------------------------------------------------------------------
// Prochází adresáře: nahoře „..“, pak podadresáře, pak soubory s danou
// příponou. A na adresáři do něj vleze, na souboru ho vybere. Distribuce
// mají každá jiné rozložení karty, takže jádro nesmí spoléhat na jedinou
// pevnou cestu — uživatel si dojde, kam potřebuje.
// =====================================================================
#include "retro_menu.h"
#include "fb_draw.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define MAX_ENTRIES   512
#define NAME_MAX_LEN  256
#define PATH_MAX_LEN  1024

// Rozložení se řídí plochou, kterou jádro ukazuje (rmenu_set_area):
// Ondra 320×255, SORD bez okraje 256×192.
static int area_w = VGA_FB_W, area_h = VGA_FB_H;

#define PANEL_X  6
#define PANEL_Y  6
#define PANEL_W  (area_w - 2 * PANEL_X)
#define PANEL_H  (area_h - 2 * PANEL_Y)
#define TEXT_X   (PANEL_X + 6)
#define LIST_Y   (PANEL_Y + 30)
#define ROW_H    10
#define FOOTER_Y (PANEL_Y + PANEL_H - 14)
#define LIST_ROWS ((FOOTER_Y - 4 - LIST_Y) / ROW_H)
#define TEXT_COLS ((PANEL_W - 12) / 6)

#define C_ERROR  VGA_RGB4(3, 1, 0)

#define REPEAT_DELAY 18     // snímků do prvního opakování
#define REPEAT_RATE  4      // pak každý 4. snímek

enum { ENTRY_PARENT = 0, ENTRY_ACTION = 1, ENTRY_DIR = 2, ENTRY_FILE = 3 };   // pořadí řazení

typedef struct {
    char name[NAME_MAX_LEN];
    uint8_t kind;
    uint8_t action;         // index akce u ENTRY_ACTION
} entry_t;

#define MAX_ACTIONS 8
static const char *action_labels[MAX_ACTIONS];
static int action_count;
static int picked_action;
static int message_is_info;

// Stránka nastavení (rmenu_open_page).
static const rmenu_page_t *page;
static int  page_sel;
static char page_title[64];
static char page_subtitle[PATH_MAX_LEN];

static entry_t entries[MAX_ENTRIES];
static int  entry_count;
static int  file_count;             // jen soubory, pro patičku
static int  selected, top;
static int  active;
static char title_text[64];
static char ext_filter[16];
static char dir_path[PATH_MAX_LEN];
static char picked[PATH_MAX_LEN];
static char message[96];
static unsigned prev_held;
static int  hold_frames;

// Kreslicí cíl pro fb_draw.c (na desce je to VGA framebuffer).
static rmenu_fb_t *draw_target;
uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return *draw_target; }

void rmenu_set_area(int w, int h) {
    area_w = w > VGA_FB_W ? VGA_FB_W : w;
    area_h = h > VGA_FB_H ? VGA_FB_H : h;
}

// ext = jedna nebo víc přípon oddělených čárkou: "bin" nebo "bin,rom".
static int has_ext(const char *name, const char *ext) {
    const char *dot = strrchr(name, '.');
    if (!dot || dot == name) return 0;
    ++dot;
    size_t dl = strlen(dot);
    while (*ext) {
        const char *comma = strchr(ext, ',');
        size_t el = comma ? (size_t)(comma - ext) : strlen(ext);
        if (el == dl && strncasecmp(dot, ext, el) == 0) return 1;
        if (!comma) break;
        ext = comma + 1;
    }
    return 0;
}

static int cmp_entries(const void *a, const void *b) {
    const entry_t *x = (const entry_t *)a, *y = (const entry_t *)b;
    if (x->kind != y->kind) return (int)x->kind - (int)y->kind;
    if (x->kind == ENTRY_ACTION) return (int)x->action - (int)y->action;
    return strcasecmp(x->name, y->name);
}

// Je položka adresář? Schválně bez stat(): od glibc 2.33 je to nový
// symbol a .so by na starších distribucích nenaběhlo.
static int is_dir_entry(const struct dirent *e) {
    if (e->d_type == DT_DIR) return 1;
    if (e->d_type == DT_REG) return 0;
    char full[PATH_MAX_LEN];                // DT_UNKNOWN, odkaz, ...
    if (snprintf(full, sizeof full, "%s/%s", dir_path, e->d_name)
            >= (int)sizeof full) return 0;
    DIR *sub = opendir(full);
    if (!sub) return 0;
    closedir(sub);
    return 1;
}

static void add_entry(const char *name, uint8_t kind) {
    if (entry_count >= MAX_ENTRIES) return;
    size_t len = strlen(name);
    if (len >= NAME_MAX_LEN) return;
    memcpy(entries[entry_count].name, name, len + 1);
    entries[entry_count].kind = kind;
    entries[entry_count].action = 0;
    ++entry_count;
    if (kind == ENTRY_FILE) ++file_count;
}

static void scan_dir(void) {
    entry_count = 0;
    file_count = 0;
    if (strcmp(dir_path, "/") != 0) add_entry("..", ENTRY_PARENT);
    for (int i = 0; i < action_count; ++i) {
        add_entry(action_labels[i], ENTRY_ACTION);
        if (entry_count) entries[entry_count - 1].action = (uint8_t)i;
    }

    DIR *d = opendir(dir_path);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            if (e->d_name[0] == '.') continue;          // ., .., skryté
            if (is_dir_entry(e)) add_entry(e->d_name, ENTRY_DIR);
            else if (has_ext(e->d_name, ext_filter))
                add_entry(e->d_name, ENTRY_FILE);
        }
        closedir(d);
    } else {
        snprintf(message, sizeof message, "Adresář nelze otevřít");
    }
    qsort(entries, (size_t)entry_count, sizeof entries[0], cmp_entries);
}

// Cesta bez koncových lomítek (kromě samotného "/").
static void trim_slashes(char *p) {
    size_t len = strlen(p);
    while (len > 1 && p[len - 1] == '/') p[--len] = '\0';
}

// Na začátku seznamu vybrat první soubor, ne „..“ — po otevření menu
// většinou chceš hrát, ne cestovat.
static void select_first_file(void) {
    selected = 0;
    for (int i = 0; i < entry_count; ++i)
        if (entries[i].kind == ENTRY_FILE) { selected = i; break; }
    top = 0;
}

static void enter_dir(const char *path) {
    // path smí ukazovat přímo do dir_path (go_parent) — snprintf se
    // shodným zdrojem a cílem je nedefinované chování, proto přes kopii.
    char tmp[PATH_MAX_LEN];
    snprintf(tmp, sizeof tmp, "%s", path);
    memcpy(dir_path, tmp, sizeof dir_path);
    trim_slashes(dir_path);
    message[0] = '\0';
    scan_dir();
    select_first_file();
}

static void go_parent(void) {
    char prev[NAME_MAX_LEN] = "";
    char *slash = strrchr(dir_path, '/');
    if (!slash) {
        enter_dir("/");
        return;
    }
    snprintf(prev, sizeof prev, "%s", slash + 1);
    if (slash == dir_path) slash[1] = '\0';         // "/foo" -> "/"
    else *slash = '\0';
    enter_dir(dir_path);
    // Kurzor na adresář, ze kterého jsme vyšli.
    for (int i = 0; i < entry_count; ++i)
        if (entries[i].kind == ENTRY_DIR && !strcmp(entries[i].name, prev)) {
            selected = i;
            break;
        }
}

void rmenu_open(const char *title, const char *dir, const char *ext) {
    snprintf(title_text, sizeof title_text, "%s", title ? title : "");
    snprintf(ext_filter, sizeof ext_filter, "%s", ext ? ext : "");
    picked[0] = '\0';
    enter_dir(dir && *dir ? dir : ".");
    // Tlačítko, kterým se menu otevřelo, se nesmí hned počítat jako stisk.
    prev_held = ~0u;
    hold_frames = 0;
    active = 1;
}

void rmenu_close(void) { active = 0; page = NULL; }
int  rmenu_active(void) { return active; }
const char *rmenu_picked_path(void) { return picked; }
const char *rmenu_current_dir(void) { return dir_path; }

void rmenu_set_message(const char *msg) {
    snprintf(message, sizeof message, "%s", msg ? msg : "");
    message_is_info = 0;
}

void rmenu_set_info(const char *msg) {
    snprintf(message, sizeof message, "%s", msg ? msg : "");
    message_is_info = 1;
}

void rmenu_set_actions(const char *const *labels, int n) {
    if (n > MAX_ACTIONS) n = MAX_ACTIONS;
    for (int i = 0; i < n; ++i) action_labels[i] = labels[i];
    action_count = n < 0 ? 0 : n;
}

int rmenu_action_id(void) { return picked_action; }

void rmenu_open_page(const char *title, const char *subtitle,
                     const rmenu_page_t *pg) {
    page = pg;
    page_sel = 0;
    snprintf(page_title, sizeof page_title, "%s", title ? title : "");
    snprintf(page_subtitle, sizeof page_subtitle, "%s", subtitle ? subtitle : "");
    message[0] = '\0';
    prev_held = ~0u;            // tlačítko, kterým se stránka otevřela
    hold_frames = 0;
}

static rmenu_action_t page_input(unsigned pressed) {
    int n = page->count();
    if (pressed & RMENU_BACK) {
        page = NULL;
        return RMENU_PAGE_CANCEL;
    }
    if (pressed & RMENU_OK) {
        page = NULL;
        return RMENU_PAGE_DONE;
    }
    if (n <= 0) return RMENU_NONE;
    if (pressed & RMENU_UP)    page_sel = page_sel > 0 ? page_sel - 1 : 0;
    if (pressed & RMENU_DOWN)  page_sel = page_sel < n - 1 ? page_sel + 1 : n - 1;
    if (pressed & RMENU_LEFT)  page->change(page_sel, -1);
    if (pressed & RMENU_RIGHT) page->change(page_sel, +1);
    return RMENU_NONE;
}

static void move(int delta) {
    if (!entry_count) return;
    selected += delta;
    if (selected < 0) selected = 0;
    if (selected >= entry_count) selected = entry_count - 1;
}

static int join_path(char *dst, size_t size, const char *dir, const char *name) {
    int n = (strcmp(dir, "/") == 0)
          ? snprintf(dst, size, "/%s", name)
          : snprintf(dst, size, "%s/%s", dir, name);
    return n > 0 && (size_t)n < size;
}

rmenu_action_t rmenu_input(unsigned held) {
    if (!active) return RMENU_NONE;

    // Po otevření čekáme, až se všechna tlačítka pustí.
    if (prev_held == ~0u) {
        if (held) return RMENU_NONE;
        prev_held = 0;
    }

    unsigned pressed = held & ~prev_held;
    unsigned nav = held & (RMENU_UP | RMENU_DOWN | RMENU_LEFT | RMENU_RIGHT);
    if (nav && nav == (prev_held & nav)) {
        ++hold_frames;
        if (hold_frames >= REPEAT_DELAY &&
            (hold_frames - REPEAT_DELAY) % REPEAT_RATE == 0)
            pressed |= nav;
    } else {
        hold_frames = 0;
    }
    prev_held = held;

    if (page) return page_input(pressed);

    // Po pohybu kurzoru stará chybová hláška už k ničemu nepatří.
    if (pressed & (RMENU_UP | RMENU_DOWN | RMENU_LEFT | RMENU_RIGHT))
        message[0] = '\0';

    if (pressed & RMENU_UP)    move(-1);
    if (pressed & RMENU_DOWN)  move(+1);
    if (pressed & RMENU_LEFT)  move(-LIST_ROWS);
    if (pressed & RMENU_RIGHT) move(+LIST_ROWS);

    if (pressed & RMENU_BACK) {
        active = 0;
        return RMENU_CLOSE;
    }
    if ((pressed & RMENU_OK) && entry_count) {
        const entry_t *e = &entries[selected];
        char path[PATH_MAX_LEN];
        if (e->kind == ENTRY_PARENT) {
            go_parent();
            return RMENU_NONE;
        }
        if (e->kind == ENTRY_ACTION) {
            picked_action = e->action;
            return RMENU_ACTION;
        }
        if (!join_path(path, sizeof path, dir_path, e->name)) {
            rmenu_set_message("Cesta je příliš dlouhá");
            return RMENU_NONE;
        }
        if (e->kind == ENTRY_DIR) {
            enter_dir(path);
            return RMENU_NONE;
        }
        snprintf(picked, sizeof picked, "%s", path);
        return RMENU_PICK;
    }
    return RMENU_NONE;
}

// Zkopíruje nejvýš `cols` znaků (ne bajtů — UTF-8). Delší text zkrátí
// zprava (from_left = 0) nebo zleva (from_left = 1, pro cesty) a
// naznačí to vlnovkou.
static void fit_text(char *dst, size_t size, const char *src, int cols,
                     int from_left) {
    int chars = 0;
    for (const char *p = src; *p; ++p)
        if (((unsigned char)*p & 0xC0u) != 0x80u) ++chars;

    if (chars <= cols) {
        snprintf(dst, size, "%s", src);
        return;
    }

    int keep = cols - 1;
    if (from_left) {
        int skip = chars - keep;
        const char *p = src;
        while (*p && skip > 0) {
            ++p;
            while (((unsigned char)*p & 0xC0u) == 0x80u) ++p;
            --skip;
        }
        snprintf(dst, size, "~%s", p);
    } else {
        const char *p = src;
        int n = 0;
        while (*p && n < keep) {
            ++p;
            while (((unsigned char)*p & 0xC0u) == 0x80u) ++p;
            ++n;
        }
        size_t len = (size_t)(p - src);
        if (len + 2 > size) len = size - 2;
        memcpy(dst, src, len);
        dst[len] = '~';
        dst[len + 1] = '\0';
    }
}

void rmenu_draw(rmenu_fb_t fb, const rmenu_fb_t background) {
    // Ztlumené pozadí: každý 2bitový kanál RGB222 na polovinu.
    for (int y = 0; y < VGA_FB_H; ++y)
        for (int x = 0; x < VGA_FB_W; ++x)
            fb[y][x] = (uint8_t)((background[y][x] >> 1) & 0x15u);

    draw_target = (rmenu_fb_t *)fb;
    fb_draw_begin();

    fb_fill_rect(PANEL_X - 1, PANEL_Y - 1, PANEL_W + 2, PANEL_H + 2, C_ACCENT);
    fb_fill_rect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, C_PANEL);

    char line[NAME_MAX_LEN + 8];
    if (page) {
        fit_text(line, sizeof line, page_title, TEXT_COLS, 0);
        fb_draw_text(TEXT_X, PANEL_Y + 6, line, C_ACCENT, C_PANEL, 1, 0);
        fit_text(line, sizeof line, page_subtitle, TEXT_COLS, 1);
        fb_draw_text(TEXT_X, PANEL_Y + 17, line, C_DIM, C_PANEL, 1, 0);
        int n = page->count();
        for (int row = 0; row < n && row < LIST_ROWS; ++row) {
            int y = LIST_Y + row * ROW_H;
            if (row == page_sel)
                fb_fill_rect(PANEL_X + 2, y - 2, PANEL_W - 4, ROW_H, C_SEL);
            int col = area_w >= 300 ? 24 : 16;     // sloupec hodnot
            fit_text(line, sizeof line, page->label(row), col - 2, 0);
            fb_draw_text(TEXT_X, y, line, C_TEXT, C_PANEL, 1, 0);
            fit_text(line, sizeof line, page->value(row), TEXT_COLS - col, 0);
            fb_draw_text(TEXT_X + col * 6, y, line, C_ACCENT, C_PANEL, 1, 0);
        }
        fb_draw_text(TEXT_X, FOOTER_Y, area_w >= 300 ? "Vlevo/vpravo změna   A uložit   B zpět"
                                    : "Vlevo/vpravo  A uložit  B zpět",
                     C_DIM, C_PANEL, 1, 0);
        return;
    }
    fit_text(line, sizeof line, title_text, TEXT_COLS, 0);
    fb_draw_text(TEXT_X, PANEL_Y + 6, line, C_ACCENT, C_PANEL, 1, 0);
    fit_text(line, sizeof line, dir_path, TEXT_COLS, 1);
    fb_draw_text(TEXT_X, PANEL_Y + 17, line, C_DIM, C_PANEL, 1, 0);

    if (selected < top) top = selected;
    if (selected >= top + LIST_ROWS) top = selected - LIST_ROWS + 1;
    for (int row = 0; row < LIST_ROWS && top + row < entry_count; ++row) {
        int idx = top + row;
        int y = LIST_Y + row * ROW_H;
        const entry_t *e = &entries[idx];
        if (idx == selected)
            fb_fill_rect(PANEL_X + 2, y - 2, PANEL_W - 4, ROW_H, C_SEL);
        if (e->kind == ENTRY_FILE) {
            fit_text(line, sizeof line, e->name, TEXT_COLS, 0);
            fb_draw_text(TEXT_X, y, line, C_TEXT, C_PANEL, 1, 0);
        } else if (e->kind == ENTRY_ACTION) {
            char name[NAME_MAX_LEN + 4];
            snprintf(name, sizeof name, "* %s", e->name);
            fit_text(line, sizeof line, name, TEXT_COLS, 0);
            fb_draw_text(TEXT_X, y, line, C_DIM, C_PANEL, 1, 0);
        } else {
            char name[NAME_MAX_LEN + 2];
            snprintf(name, sizeof name, "%s/", e->name);
            fit_text(line, sizeof line, name, TEXT_COLS, 0);
            fb_draw_text(TEXT_X, y, line, C_ACCENT, C_PANEL, 1, 0);
        }
    }
    if (!file_count && entry_count < LIST_ROWS)
        fb_draw_text(TEXT_X, LIST_Y + entry_count * ROW_H + 4,
                     "Žádné soubory", C_DIM, C_PANEL, 1, 0);

    if (message[0]) {
        fit_text(line, sizeof line, message, TEXT_COLS, 0);
        fb_draw_text(TEXT_X, FOOTER_Y, line,
                     message_is_info ? C_ACCENT : C_ERROR, C_PANEL, 1, 0);
    } else {
        fb_draw_text(TEXT_X, FOOTER_Y, "A otevřít / nahrát   B zpět",
                     C_DIM, C_PANEL, 1, 0);
    }
}
