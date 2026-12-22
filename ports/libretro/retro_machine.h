// =====================================================================
// retro_machine.h — co libretro jádro potřebuje navíc od stroje.
// ---------------------------------------------------------------------
// Emulaci samotnou dodává machine_iface_t z core/machine.h, beze změny
// proti desce picoM8. Tahle tabulka přidává jen věci, které na desce
// řeší menu a SD karta: mapování gamepadu, nahrání souboru z paměti,
// volby jádra a uložené pozice (save states).
//
// Každý stroj = vlastní jádro (retro_<stroj>.c + Makefile MACHINE=…),
// které tuto tabulku dodá jako `retro_machine`.
// =====================================================================
#ifndef PICOM8_RETRO_MACHINE_H
#define PICOM8_RETRO_MACHINE_H

#include <stddef.h>
#include <stdint.h>
#include "libretro.h"
#include "machine.h"
#include "retro_menu.h"

#ifdef __cplusplus
extern "C" {
#endif

// Údaje pro zápis systému do EmulationStation (retro_es.c).
typedef struct {
    const char *label;          // do značek v es_systems.cfg: "Ondra"
    const char *action;         // položka menu: "Přidat Ondru do …"
    const char *name;           // <name>: "ondra"
    const char *fullname;       // <fullname>
    const char *manufacturer;
    const char *release;
    const char *roms_dir;       // <path>: "/storage/roms/ondra"
    const char *extensions;     // <extension>: ".bin .BIN"
} retro_es_info_t;

typedef struct {
    const machine_iface_t *machine;

    const char *menu_title;         // nadpis menu výběru souboru
    const char *content_ext;        // přípony souborů v menu, "bin,rom"
    const char *valid_extensions;   // pro frontend: "bin|rom"
    const char *library_name;       // "picoM8 Ondra"
    // Kde hledat soubory, když se jádro spustí bez obsahu (Start Core).
    // Zkouší se postupně a bere se první existující adresář:
    //   <system>/<system_subdir>      (např. bios/ondra/bins)
    //   <rodič system>/<roms_subdir>  (ROCKNIX: system = /storage/roms/bios,
    //                                  takže /storage/roms/ondra)
    //   <system>
    const char *system_subdir;
    const char *roms_subdir;
    int warmup_frames;              // snímky ROM po resetu před nahráním obsahu

    // Přesná snímková frekvence stroje (smí se měnit volbou, pak
    // apply_options vrátí RM_AV_CHANGED).
    double (*fps)(void);
    // Výřez framebufferu stroje, který jde do frontendu. NULL = celý.
    void (*viewport)(unsigned *x, unsigned *y, unsigned *w, unsigned *h);
    float aspect;                   // poměr stran výstupu (4:3)

    // Definice voleb jádra (NULL-ukončené). Volá se z retro_set_environment;
    // stroj si smí seznam sestavit za běhu (např. EPROM ze systémového
    // adresáře), proto funkce a ne pevná tabulka.
    const struct retro_core_option_definition *(*options)(retro_environment_t env);

    // Přečte volby jádra (volá se při startu a po každé změně).
    // Vrací kombinaci RM_RESTARTED (stroj znovu nabootoval, zahodit zvuk)
    // a RM_AV_CHANGED (jiná frekvence nebo rozměr obrazu).
    int  (*apply_options)(retro_environment_t env);
    // Jen kontrola obsahu, stroje se nedotkne. Do *fresh zapíše 1, pokud
    // obsah chce stroj po teplém resetu (RAM zůstává, náběh ROM v jádře), 0 pokud se
    // o start postará load_content sám nebo jde o data pro běžící program.
    // Smí být NULL (pak se reset dělá vždy).
    int  (*check_content)(const uint8_t *data, size_t len, int *fresh,
                          char *err, size_t err_size);
    // Nahraje obsah do stroje. Vrací 1, jinak 0 a hlášku v err.
    int  (*load_content)(const uint8_t *data, size_t len,
                         char *err, size_t err_size);
    // Bez obsahu (Start Core) — výchozí stav stroje. Smí být NULL.
    void (*load_no_content)(void);

    // Konec snímku (po run_frame): např. dogenerovat zvuk. Smí být NULL.
    void (*end_frame)(void);

    size_t (*state_size)(void);
    int  (*state_save)(void *data, size_t size);
    int  (*state_load)(const void *data, size_t size);
    void (*before_boot)(void);      // smí být NULL (alokace, ROM)
    void (*after_boot)(void);       // smí být NULL

    retro_es_info_t es;
} retro_machine_t;

#define RM_RESTARTED  1
#define RM_AV_CHANGED 2

// Jediný stroj jádra; vybírá se při překladu (Makefile MACHINE=…).
extern const retro_machine_t retro_machine;


#ifdef __cplusplus
}
#endif

#endif
