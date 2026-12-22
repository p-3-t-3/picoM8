// =====================================================================
// retro_menu.h — menu jádra: výběr souboru z adresáře a jeho nahrání.
// ---------------------------------------------------------------------
// Kreslí se do stejného 1B/pixel framebufferu jako stroj, sdíleným
// platform/fb_draw.c (font 5×7 s českou diakritikou). Vypadá proto
// stejně jako menu na desce picoM8, jen se ovládá gamepadem.
// =====================================================================
#ifndef PICOM8_RETRO_MENU_H
#define PICOM8_RETRO_MENU_H

#include <stdint.h>
#include "vga.h"            // VGA_FB_W, VGA_FB_H

#ifdef __cplusplus
extern "C" {
#endif

// Bity tlačítek pro rmenu_input().
#define RMENU_UP     0x01u
#define RMENU_DOWN   0x02u
#define RMENU_LEFT   0x04u
#define RMENU_RIGHT  0x08u
#define RMENU_OK     0x10u
#define RMENU_BACK   0x20u

typedef enum {
    RMENU_NONE = 0,     // menu zůstává otevřené
    RMENU_CLOSE,        // zavřít a pokračovat v emulaci
    RMENU_PICK,         // uživatel vybral soubor, viz rmenu_picked_path()
    RMENU_ACTION,       // uživatel vybral akci, viz rmenu_action_id()
    RMENU_PAGE_DONE,    // stránka potvrzena (A) — volající uloží
    RMENU_PAGE_CANCEL   // stránka zavřena bez uložení (B / Select)
} rmenu_action_t;

// Stránka nastavení: řádky „popis — hodnota“. Nahoru/dolů výběr řádku,
// vlevo/vpravo změna hodnoty. A potvrdí (volající uloží), B zavře bez
// uložení — stejně jako všude jinde v menu: A ano, B zpět.
typedef struct {
    int         (*count)(void);
    const char *(*label)(int row);
    const char *(*value)(int row);
    void        (*change)(int row, int delta);   // delta = -1 / +1
} rmenu_page_t;

// Otevře stránku nad otevřeným seznamem souborů (ten zůstane, kde byl).
void rmenu_open_page(const char *title, const char *subtitle,
                     const rmenu_page_t *page);

// Akce zobrazené v menu nad adresáři (např. instalace do EmulationStation).
// labels musí žít, dokud je menu otevřené; n <= 8.
void rmenu_set_actions(const char *const *labels, int n);
int  rmenu_action_id(void);
// Kladná hláška v patičce (rmenu_set_message je pro chyby).
void rmenu_set_info(const char *msg);

typedef uint8_t rmenu_fb_t[VGA_FB_H][VGA_FB_W];

// Otevře menu nad adresářem `dir`: podadresáře a soubory s příponou `ext`.
// A na adresáři do něj vstoupí, „..“ vede o úroveň výš.
void rmenu_open(const char *title, const char *dir, const char *ext);
void rmenu_close(void);
int  rmenu_active(void);

// held = aktuálně držená tlačítka (RMENU_*); hrany a autorepeat řeší menu.
rmenu_action_t rmenu_input(unsigned held);
const char *rmenu_picked_path(void);
// Adresář, ve kterém menu právě stojí (uživatel v něm mohl cestovat).
const char *rmenu_current_dir(void);
void rmenu_set_message(const char *msg);    // chybová hláška v patičce

// Plocha, do které se menu kreslí (levý horní roh framebufferu).
void rmenu_set_area(int w, int h);

// Nakreslí ztlumený `background` a přes něj panel menu do `fb`.
void rmenu_draw(rmenu_fb_t fb, const rmenu_fb_t background);

#ifdef __cplusplus
}
#endif

#endif
