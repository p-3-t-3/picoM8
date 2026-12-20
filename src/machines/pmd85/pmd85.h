// PMD 85 shared machine internals.
#ifndef PICOM8_PMD85_H
#define PICOM8_PMD85_H

#include <stdint.h>
#include "../../core/machine.h"
#include "../../core/video.h"

#define PMD85_CPU_HZ       2048000u
#define PMD85_FPS          50
#define PMD85_FRAME_TSTATES (PMD85_CPU_HZ / PMD85_FPS)

#define PMD85_RAM_SIZE     0x10000u     // sdílená machine_ram
#define PMD85_MONITOR_SIZE 0x1000u
#define PMD85_MONITOR_MAX_SIZE 0x2000u
#define PMD85_VRAM_START   0xC000u
#define PMD85_VRAM_SIZE    0x4000u
#define PMD85_SCREEN_W     288
#define PMD85_SCREEN_H     256

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PMD85_VARIANT_1 = 0,
    PMD85_VARIANT_2,
    PMD85_VARIANT_2A,
    PMD85_VARIANT_3,
    PMD85_MODEL_COUNT,              // PMD 85 models offered in its menu
    // Mato (Statny majetok Zavadka, 1989) is its own machine in the machine
    // list, built on the PMD 85 board model (mato_machine.c).
    PMD85_VARIANT_MATO = PMD85_MODEL_COUNT,
    PMD85_VARIANT_COUNT
} pmd85_variant_id_t;

// Režim obrazovky: barevné atributy (RGB) nebo monofosfor s blikáním.
typedef enum {
    PMD85_VIDEO_COLOR = 0,          // RGB 85-1/2/2A, výchozí
    PMD85_VIDEO_COLOR3,             // RGB 85-3
    PMD85_VIDEO_MONO_GREEN,         // TV/CV, zelený monitor
    PMD85_VIDEO_GREY,               // TV/CV, šedý monitor
    PMD85_VIDEO_PMD_COUNT,
    // Mato shows bits 0-5 only, in one phosphor colour.
    PMD85_VIDEO_MATO_WHITE = PMD85_VIDEO_PMD_COUNT,
    PMD85_VIDEO_MATO_GREEN,
    PMD85_VIDEO_MATO_AMBER,
    PMD85_VIDEO_MODE_COUNT
} pmd85_video_mode_t;

typedef struct {
    pmd85_variant_id_t id;
    const char *name;
    pmd85_video_mode_t video_mode;
    const char *monitor_file;
    const char *module_file;
    uint16_t monitor_size;          // 4 or 8 KB; Mato's ROM is 16 KB
    uint8_t all_ram;
} pmd85_variant_t;

#define PMD85_MATO_ROM_SIZE 0x4000u

// Z každého obrazového řádku VRAM (64 bajtů) je vidět jen 48 sloupců,
// takže snapshot nese jen ty: 12 kB místo 16 kB, dvakrát.
#define PMD85_VIDEO_COLS   48u
#define PMD85_VRAM_ROW     64u

typedef struct {
    uint8_t vram[PMD85_VIDEO_COLS * PMD85_SCREEN_H];
    uint8_t video_mode;
    uint8_t blink_on;
} pmd85_video_snapshot_t;

extern const video_source_t pmd85_video_source;

void pmd85_bus_init(const pmd85_variant_t *variant);
void pmd85_bus_reset(int clear_ram);
void pmd85_bus_advance(uint32_t tstates);
uint8_t *pmd85_ram(void);
// Režim obrazovky (pmd85_video.c). Přepíná se v menu jako barva monitoru
// u Ondry; snapshot si ho nese, takže Core 1 kreslí vždy podle aktuálního.
int         pmd85_video_mode_get(void);
void        pmd85_video_mode_set(int mode);
const char *pmd85_video_mode_name(int mode);
uint8_t     pmd85_video_mode_swatch(int mode);
// Next screen mode of the running machine's own set (PMD 85 or Mato).
int         pmd85_video_mode_next(int mode);

// Built-in ROM of a variant: MONIT 1 on 85-1, BASIC-G on Mato.
// Returns 0 when the variant has none.
int pmd85_load_builtin_monitor(pmd85_variant_id_t id);
int pmd85_has_builtin_monitor(pmd85_variant_id_t id);
const char *pmd85_builtin_monitor_name(pmd85_variant_id_t id);
int pmd85_load_monitor(const uint8_t *data, uint32_t len);
// Adopt a successfully read heap image; the bus releases the previous image.
void pmd85_take_monitor(uint8_t *data, uint32_t len);

uint8_t pmd85_led_state(void);
// Mato: the reset ROM mirror ends when the CPU first runs above 7FFFh.
int  pmd85_bus_rom_mirrored(void);
void pmd85_bus_end_rom_mirror(void);
void pmd85_keyboard_update(void);
void pmd85_keyboard_reset(void);
uint8_t pmd85_keyboard_read_b(uint8_t port_a);

// Mato keyboard (mato_keyboard.c): 7 columns on PA (active 0), rows on PB,
// EOL on PB7 for any column; STOP, SHIFT and CNT on PC4-PC6 (active 0).
void mato_keyboard_init(const uint8_t *rom);
void mato_keyboard_update(void);
void mato_keyboard_reset(void);
uint8_t mato_keyboard_read_b(uint8_t port_a);
uint8_t mato_keyboard_read_c(void);
// Mato video brake (mato_machine.c): 8080 cycle adjustments, see
// i8080_set_cycle_adjust().
const uint8_t *mato_cycle_adjust(void);

const pmd85_variant_t *pmd85_default_variant(void);
const pmd85_variant_t *pmd85_variant_get(pmd85_variant_id_t id);
const pmd85_variant_t *pmd85_current_variant(void);
int pmd85_select_variant(pmd85_variant_id_t id);

// --- start a menu (pmd85_menu.c, Core 1) ---
extern const machine_menu_t pmd85_menu;
extern const machine_menu_t mato_menu;
int pmd85_menu_prepare(void);
int mato_menu_prepare(void);
int pmd85_tape_status(machine_tape_status_t *status);

#ifdef __cplusplus
}
#endif

#endif
