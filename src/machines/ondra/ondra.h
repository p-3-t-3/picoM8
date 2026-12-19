// Vnitřní rozhraní Ondry SPO 186 — sdílené mezi sběrnicí, obrazem a
// strojovou tabulkou. Ven z adresáře machines/ondra/ nic z toho nejde.
#ifndef PICOM8_ONDRA_H
#define PICOM8_ONDRA_H

#include <stdint.h>
#include "../../core/machine.h"
#include "../../core/video.h"

#define ONDRA_CPU_HZ        2000000u
#define ONDRA_FPS           50
#define ONDRA_VRAM_START    0xD800u
#define ONDRA_VRAM_SIZE     (0x10000u - ONDRA_VRAM_START)   // 10240 B
#define ONDRA_VIDEO_COLS    40
#define ONDRA_FB_W          320
#define ONDRA_FB_H          255

#ifdef __cplusplus
extern "C" {
#endif

// Stav obrazu, který Core 0 předává Core 1. Kromě VRAM stačí dvě hodnoty:
// počet aktivních řádků z čítače 8253 a příznak zapnutého obrazu.
typedef struct {
    uint8_t vram[ONDRA_VRAM_SIZE];
    uint8_t rows;
    uint8_t enabled;
} ondra_video_snapshot_t;

// --- sběrnice a stav stroje (ondra_bus.c) ---
void     ondra_bus_init(const uint8_t *rom_a, int len_a,
                        const uint8_t *rom_b, int len_b);
void     ondra_bus_reset(int clear_ram);
void     ondra_bus_advance(uint32_t tstates);
void     ondra_bus_reset_audio_latch(void);
uint8_t *ondra_ram(void);
uint8_t  ondra_video_rows(void);
uint8_t  ondra_led_state(void);       // bit 0 LED1, bit 1 LED2
int      ondra_video_enabled(void);
void     ondra_set_key_matrix(const uint8_t rows[10]);
void     ondra_set_tape_input(uint8_t level);
void     ondra_map_ram(void);
void     ondra_write_ram(uint16_t addr, const uint8_t *data, uint16_t len);
void     ondra_jump(uint16_t addr);
void     ondra_request_nmi(void);
int      ondra_take_nmi(void);
int      ondra_reset_frame(void);

typedef struct {
    uint8_t port03, port0a, port09, melodik_stb, rows, sound_tone, cassette_out;
} ondra_bus_state_t;
void ondra_bus_get_state(ondra_bus_state_t *state);
void ondra_bus_set_state(const ondra_bus_state_t *state, const uint8_t *rom16k);
void ondra_bus_read_rom(uint32_t offset, uint8_t *data, uint32_t len);
const uint8_t *ondra_bus_rom_pointer(void);

// --- obraz (ondra_video.c) ---
typedef enum {
    ONDRA_MONITOR_WHITE = 0,
    ONDRA_MONITOR_GREEN,
    ONDRA_MONITOR_AMBER,
    ONDRA_MONITOR_COUNT
} ondra_monitor_color_t;

extern const video_source_t ondra_video_source;
int         ondra_monitor_color_get(void);
void        ondra_monitor_color_set(int index);
const char *ondra_monitor_color_name(int index);

// --- menu a média (ondra_menu.c, jen firmware, Core 1) ---
extern const machine_menu_t ondra_menu;
int ondra_menu_prepare(void);
void ondra_boot_selected(void);         // Core 0: EPROM z prepare()
int ondra_tape_status(machine_tape_status_t *status);

#ifdef __cplusplus
}
#endif

#endif
