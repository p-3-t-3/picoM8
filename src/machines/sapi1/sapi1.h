#ifndef PICOM8_SAPI1_H
#define PICOM8_SAPI1_H

#include "../../core/machine.h"
#include "../../platform/sd_files.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SAPI1_CPU_HZ 2000000u
#define SAPI1_SLOTS 8
#define SAPI1_ROM_BANKS 5
enum { SAPI1_EMPTY, SAPI1_JPR, SAPI1_AND, SAPI1_REM_A,
       SAPI1_DSM, SAPI1_RAM, SAPI1_REM_B, SAPI1_BOARD_COUNT };
enum { SAPI1_ROM_NONE, SAPI1_ROM_BASIC, SAPI1_ROM_MIKOS,
       SAPI1_ROM_BASIC_1K, SAPI1_ROM_SD };
enum { SAPI1_ZPS1, SAPI1_ZPS2, SAPI1_MINIMAL, SAPI1_PRESET_COUNT };
enum { SAPI1_MONITOR_WHITE, SAPI1_MONITOR_GREEN, SAPI1_MONITOR_AMBER,
       SAPI1_MONITOR_COUNT };

typedef struct {
    uint8_t source;
    char path[SD_FILE_PATH_MAX];
} sapi1_rom_ref_t;

typedef struct {
    uint8_t ram_kb, ram_window, eprom_2716;
    uint8_t enabled[2], window[2];
} sapi1_rem_config_t;

typedef struct {
    uint8_t slots[SAPI1_SLOTS];
    uint8_t keyboard_consul, jpr_ram, jpr_rom_8k;
    uint8_t ram_kb, ram_jumpers, dsm_base;
    sapi1_rem_config_t rem[2];
    /* JPR, REM-A E/F, REM-B E/F. Row images contain consecutive sockets. */
    sapi1_rom_ref_t rom[SAPI1_ROM_BANKS];
} sapi1_config_t;

typedef struct {
    const uint8_t *data;
    uint16_t size;
    uint8_t owned;
} sapi1_rom_image_t;

typedef int (*sapi1_reader_t)(void *ctx, uint32_t offset, uint8_t *dst, size_t len);
typedef struct {
    sapi1_reader_t read;
    void *ctx;
    uint32_t size, start, progress_end;
    volatile uint32_t offset;
    uint16_t remaining;
    uint64_t time, next, end_at;
    uint32_t noise;
    uint8_t ended, failed;
} sapi1_tape_t;

typedef struct {
    sapi1_config_t config, pending;
    sapi1_rom_image_t rom[SAPI1_ROM_BANKS];
    const uint8_t *read_page[64];
    uint8_t *write_page[64];
    uint8_t installed[SAPI1_BOARD_COUNT];
    uint8_t matrix[5], auxiliary, output, p2_output;
    uint8_t output_seen;            /* output bits set since the LED query */
    uint8_t irq_status, irq_disabled, external_irq;
    uint8_t consul_queue[32], consul_head, consul_tail, consul_ack;
    int16_t consul_current;
    uint8_t previous_keys[6];
    uint8_t dsm_control, uart_control, rx_data, dr, tbre, overrun;
    uint8_t rx_line_byte;
    uint64_t rx_line_at;
    uint32_t tx_countdown;
    uint8_t tx_data;
    uint8_t reconfigure, input_reset;
    uint64_t cycles, frame_target;
    sapi1_tape_t tape;
} sapi1_state_t;

extern sapi1_state_t *sapi1;
extern const uint8_t sapi1_basic_rom[4096], sapi1_mikos_rom[4096];
extern const uint8_t sapi1_basic_1k_rom[4096];
extern const uint8_t sapi1_font[64][7];
extern const video_source_t sapi1_video_source;
extern const machine_menu_t sapi1_menu;
extern const machine_iface_t sapi1_machine;

int sapi1_allocate(void);
const char *sapi1_board_name(unsigned board);
void sapi1_config_preset(sapi1_config_t *config, unsigned preset);
int sapi1_config_validate(const sapi1_config_t *config, char *error, size_t size);
int sapi1_board_present(const sapi1_config_t *config, unsigned board);
size_t sapi1_config_encode(const sapi1_config_t *config, uint8_t *data, size_t capacity);
int sapi1_config_decode(sapi1_config_t *config, const uint8_t *data, size_t size);
int sapi1_commit(const sapi1_config_t *config, sapi1_rom_image_t images[5]);
void sapi1_bus_boot(void);
void sapi1_bus_reset(int power_on);
uint8_t sapi1_mem_read(uint16_t address);
void sapi1_mem_write(uint16_t address, uint8_t value);
uint8_t sapi1_io_read(uint16_t port);
void sapi1_io_write(uint16_t port, uint8_t value);
int sapi1_irq_ack(void);
int sapi1_step(void);
void sapi1_keyboard_update(void);
int sapi1_monitor_color_get(void);
void sapi1_monitor_color_set(int index);
const char *sapi1_monitor_color_name(int index);
uint8_t sapi1_monitor_color_value(void);
int sapi1_key(unsigned ascii, int pressed);
void sapi1_consul_char(uint8_t value);
uint32_t sapi1_char_cycles(void);

int sapi1_tape_validate(sapi1_reader_t reader, void *ctx, uint32_t size,
                       uint32_t *start);
int sapi1_tape_attach(sapi1_reader_t reader, void *ctx, uint32_t size);
void sapi1_tape_rewind(void);
void sapi1_tape_eject(void);
int sapi1_tape_progress_percent(void);
static inline void sapi1_tape_advance(uint32_t cycles) {
    if ((sapi1->dsm_control & 0x30) == 0x30) sapi1->tape.time += cycles;
}
int sapi1_tape_byte(void);

int sapi1_storage_apply(const sapi1_config_t *config);
int sapi1_storage_mount(const char *path);
const char *sapi1_storage_error(void);
const char *sapi1_storage_tape_name(void);
int sapi1_storage_load_config(sapi1_config_t *config);
int sapi1_storage_save_config(const sapi1_config_t *config);
void sapi1_release(void);
int sapi1_menu_prepare(void);

#ifdef __cplusplus
}
#endif
#endif
