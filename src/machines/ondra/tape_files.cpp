#include "tape_files.h"

#include <SD.h>
#include "sd_files.h"
#include "picom8_sections.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern "C" {
#include "ondra.h"
#include "sn76489.h"
#include "usb_keyboard_host.h"
}
#define TAP_INIT_PAUSE_BITS  (100u * 8u)
#define TAP_PILOT_BITS       (200u * 8u)

#ifndef PICOM8_TAP_HALF_WAVE_TSTATES
#ifdef PICOONDRA_TAP_HALF_WAVE_TSTATES
#define PICOM8_TAP_HALF_WAVE_TSTATES PICOONDRA_TAP_HALF_WAVE_TSTATES
#else
#define PICOM8_TAP_HALF_WAVE_TSTATES 407u
#endif
#endif

#define TAP_HALF_WAVE_TSTATES PICOM8_TAP_HALF_WAVE_TSTATES

typedef struct {
    int blocks;
    uint32_t data_bytes;
} tape_info_t;

static char last_error[80];
static int last_blocks;
static uint32_t last_data_bytes;
static volatile ondra_tape_state_t play_state = ONDRA_TAPE_STOPPED;
static char play_name[SD_FILE_NAME_MAX];

typedef enum {
    PLAY_NEED_BLOCK,
    PLAY_INIT_PAUSE,
    PLAY_PILOT_HEADER,
    PLAY_PILOT_HEADER_TAIL,
    PLAY_HEADER,
    PLAY_HEADER_FINAL,
    PLAY_MID_PAUSE,
    PLAY_PILOT_DATA,
    PLAY_PILOT_DATA_TAIL,
    PLAY_DATA,
    PLAY_DATA_FINAL,
    PLAY_END_PAUSE,
} play_stage_t;

static File play_file;
static int play_file_open;
static int play_active;
static uint32_t play_pos;
static uint32_t play_total;
static uint8_t play_header[25];
static uint16_t play_header_pos;
static uint16_t play_block_len;
static uint32_t play_data_remaining;
static uint32_t play_bits_remaining;
static uint8_t play_stage_started;
static play_stage_t play_stage;
static uint8_t play_source_mod;
static uint8_t play_byte;
static uint8_t play_byte_bit;
static uint8_t play_byte_active;
static uint8_t play_raw_byte;
static uint8_t play_raw_bit;
static uint8_t play_raw_active;
static uint8_t play_wave_bit;
static uint8_t play_wave_phase;
static uint32_t play_wave_remaining;
static uint8_t play_motor_on;

static void set_error(const char *message) {
    sd_copy_name(last_error, sizeof last_error,
                 message ? message : "Neznama chyba TAP");
}

static int read_exact(File &file, uint8_t *dst, size_t len) {
    return sd_read_exact(file, dst, len);
}

static int read_u8(File &file, uint8_t *value) {
    return read_exact(file, value, 1);
}

static int read_play_u8(uint8_t *value) {
    int got = play_file.read(value, 1);
    if (got != 1) {
        set_error("TAP nelze cist");
        return 0;
    }
    ++play_pos;
    return 1;
}

static int skip_optional_lf_cr(File &file, uint32_t *pos, uint32_t total) {
    while (*pos < total) {
        int ch = file.read();
        if (ch < 0) {
            set_error("TAP nelze cist");
            return 0;
        }
        if (ch != 0x0au && ch != 0x0du) {
            if (!file.seek(*pos)) {
                set_error("TAP nelze cist");
                return 0;
            }
            return 1;
        }
        ++*pos;
    }
    return 1;
}

static int validate_tap(File &file, tape_info_t *info) {
    memset(info, 0, sizeof *info);
    uint32_t pos = 0;
    uint32_t total = file.size();

    while (pos < total) {
        uint8_t header[25];
        if (total - pos < sizeof header ||
            !read_exact(file, header, sizeof header)) {
            set_error("Neocekavany konec hlavicky TAP");
            return 0;
        }
        pos += sizeof header;

        if (header[0] != 'H') {
            set_error("Spatny priznak hlavicky TAP");
            return 0;
        }
        if (header[16] != 'D') {
            set_error("Spatny typ hlavicky TAP");
            return 0;
        }

        uint8_t header_checksum = 0;
        for (int i = 1; i < 24; ++i)
            header_checksum = (uint8_t)(header_checksum + header[i]);
        if (header[24] != header_checksum) {
            set_error("Spatny kontrolni soucet hlavicky TAP");
            return 0;
        }

        uint16_t block_len = (uint16_t)(header[21] | (header[22] << 8));
        if (!skip_optional_lf_cr(file, &pos, total)) return 0;

        uint8_t marker;
        if (!read_u8(file, &marker)) {
            set_error("Chybi datovy blok TAP");
            return 0;
        }
        ++pos;
        if (marker != 'D') {
            set_error("Spatny datovy priznak TAP");
            return 0;
        }

        if (total - pos < (uint32_t)block_len + 1u) {
            set_error("Zkraceny datovy blok TAP");
            return 0;
        }

        uint8_t checksum = 0;
        uint8_t buf[128];
        uint16_t done = 0;
        while (done < block_len) {
            size_t want = (size_t)(block_len - done);
            if (want > sizeof buf) want = sizeof buf;
            if (!read_exact(file, buf, want)) {
                set_error("Chyba pri cteni TAP");
                return 0;
            }
            for (size_t i = 0; i < want; ++i)
                checksum = (uint8_t)(checksum + buf[i]);
            done = (uint16_t)(done + want);
        }
        pos += block_len;

        uint8_t stored_checksum;
        if (!read_u8(file, &stored_checksum)) {
            set_error("Chybi kontrolni soucet TAP");
            return 0;
        }
        ++pos;

        if (stored_checksum != checksum) {
            set_error("Spatny kontrolni soucet TAP");
            return 0;
        }

        ++info->blocks;
        info->data_bytes += block_len;
        if (!skip_optional_lf_cr(file, &pos, total)) return 0;
    }

    if (info->blocks > 0) return 1;
    set_error("Prazdny TAP");
    return 0;
}

static void play_close_file(void) {
    if (play_file_open) {
        play_file.close();
        play_file_open = 0;
    }
}

void ondra_tape_file_stop(void) {
    play_active = 0;
    play_state = ONDRA_TAPE_STOPPED;
    play_name[0] = 0;
    play_close_file();
    play_wave_remaining = 0;
    play_wave_phase = 0;
    play_byte_active = 0;
    play_raw_active = 0;
    ondra_set_tape_input(1);
    sn76489_tape_monitor_set(0, 0);
}

__attribute__((noinline)) static void play_finish(ondra_tape_state_t state) {
    play_active = 0;
    play_state = state;
    play_close_file();
    play_wave_remaining = 0;
    play_wave_phase = 0;
    play_byte_active = 0;
    play_raw_active = 0;
    ondra_set_tape_input(1);
    sn76489_tape_monitor_set(0, 0);
}

static void play_update_transport_state(void) {
    if (!play_active) return;
    play_state = play_motor_on ? ONDRA_TAPE_PLAYING : ONDRA_TAPE_ARMED;
    if (!play_motor_on) {
        ondra_set_tape_input(1);
        sn76489_tape_monitor_set(0, 0);
    }
}

static uint32_t play_aligned_pause_bits(void) {
    uint8_t rest = play_source_mod & 7u;
    return rest ? (uint32_t)(16u - rest) : 16u;
}

static void play_start_byte(uint8_t value) {
    play_byte = value;
    play_byte_bit = 0;
    play_byte_active = 1;
}

static void play_start_raw_byte(uint8_t value) {
    play_raw_byte = value;
    play_raw_bit = 0;
    play_raw_active = 1;
}

static int play_emit_bit(uint8_t bit, uint8_t *out) {
    *out = bit ? 1u : 0u;
    play_source_mod = (uint8_t)((play_source_mod + 1u) & 7u);
    return 1;
}

static int play_next_byte_bit(uint8_t *out) {
    uint8_t bit;
    if (play_byte_bit == 0)
        bit = (uint8_t)((play_byte & 1u) ^ 1u);
    else
        bit = (uint8_t)((play_byte >> (play_byte_bit - 1u)) & 1u);

    ++play_byte_bit;
    if (play_byte_bit >= 9u) play_byte_active = 0;
    return play_emit_bit(bit, out);
}

static int play_next_raw_bit(uint8_t *out) {
    uint8_t bit = (uint8_t)((play_raw_byte >> play_raw_bit) & 1u);
    ++play_raw_bit;
    if (play_raw_bit >= 8u) play_raw_active = 0;
    return play_emit_bit(bit, out);
}

static int play_skip_optional_lf_cr(void) {
    while (play_pos < play_total) {
        int ch = play_file.read();
        if (ch < 0) {
            set_error("TAP nelze cist");
            return 0;
        }
        if (ch != 0x0au && ch != 0x0du) {
            if (!play_file.seek(play_pos)) {
                set_error("TAP nelze cist");
                return 0;
            }
            return 1;
        }
        ++play_pos;
    }
    return 1;
}

static int play_load_next_block(void) {
    if (play_pos >= play_total) return 0;
    if (play_total - play_pos < sizeof play_header ||
        play_file.read(play_header, sizeof play_header) !=
            (int)sizeof play_header) {
        set_error("Neocekavany konec hlavicky TAP");
        return 0;
    }
    play_pos += sizeof play_header;

    if (play_header[0] != 'H') {
        set_error("Spatny priznak hlavicky TAP");
        return 0;
    }
    if (play_header[16] != 'D') {
        set_error("Spatny typ hlavicky TAP");
        return 0;
    }

    play_block_len = (uint16_t)(play_header[21] | (play_header[22] << 8));
    if (!play_skip_optional_lf_cr()) return 0;

    play_header_pos = 0;
    play_data_remaining = (uint32_t)play_block_len + 2u;
    play_bits_remaining = TAP_INIT_PAUSE_BITS;
    play_stage_started = 0;
    play_stage = PLAY_INIT_PAUSE;
    return 1;
}

static int play_next_source_bit(uint8_t *out) {
    for (;;) {
        if (play_byte_active) return play_next_byte_bit(out);
        if (play_raw_active) return play_next_raw_bit(out);

        switch (play_stage) {
        case PLAY_NEED_BLOCK:
            if (!play_load_next_block()) return 0;
            break;

        case PLAY_INIT_PAUSE:
            if (play_bits_remaining) {
                --play_bits_remaining;
                return play_emit_bit(0, out);
            }
            play_bits_remaining = TAP_PILOT_BITS;
            play_stage = PLAY_PILOT_HEADER;
            break;

        case PLAY_PILOT_HEADER:
            if (play_bits_remaining) {
                --play_bits_remaining;
                return play_emit_bit(1, out);
            }
            play_start_raw_byte(0x7f);
            play_stage = PLAY_PILOT_HEADER_TAIL;
            break;

        case PLAY_PILOT_HEADER_TAIL:
            play_stage = PLAY_HEADER;
            break;

        case PLAY_HEADER:
            if (play_header_pos < sizeof play_header) {
                play_start_byte(play_header[play_header_pos++]);
                break;
            }
            play_stage = PLAY_HEADER_FINAL;
            play_stage_started = 0;
            break;

        case PLAY_HEADER_FINAL:
            if (!play_stage_started) {
                play_stage_started = 1;
                play_start_byte(0);
                break;
            }
            play_bits_remaining = play_aligned_pause_bits();
            play_stage = PLAY_MID_PAUSE;
            break;

        case PLAY_MID_PAUSE:
            if (play_bits_remaining) {
                --play_bits_remaining;
                return play_emit_bit(0, out);
            }
            play_bits_remaining = TAP_PILOT_BITS;
            play_stage = PLAY_PILOT_DATA;
            break;

        case PLAY_PILOT_DATA:
            if (play_bits_remaining) {
                --play_bits_remaining;
                return play_emit_bit(1, out);
            }
            play_start_raw_byte(0x7f);
            play_stage = PLAY_PILOT_DATA_TAIL;
            break;

        case PLAY_PILOT_DATA_TAIL:
            play_stage = PLAY_DATA;
            break;

        case PLAY_DATA:
            if (play_data_remaining) {
                uint8_t value;
                if (!read_play_u8(&value)) return 0;
                --play_data_remaining;
                play_start_byte(value);
                break;
            }
            if (!play_skip_optional_lf_cr()) return 0;
            play_stage = PLAY_DATA_FINAL;
            play_stage_started = 0;
            break;

        case PLAY_DATA_FINAL:
            if (!play_stage_started) {
                play_stage_started = 1;
                play_start_byte(0);
                break;
            }
            play_bits_remaining = play_aligned_pause_bits();
            play_stage = PLAY_END_PAUSE;
            break;

        case PLAY_END_PAUSE:
            if (play_bits_remaining) {
                --play_bits_remaining;
                return play_emit_bit(0, out);
            }
            play_stage = PLAY_NEED_BLOCK;
            break;
        }
    }
}

// Wave-phase and finish work stays in flash; only the per-instruction
// countdown in ondra_tape_advance() runs from the Z80 SRAM overlay.
__attribute__((noinline)) static int play_start_next_wave_phase(void) {
    uint8_t level;
    if (play_wave_phase == 0u) {
        if (!play_next_source_bit(&play_wave_bit)) return 0;
        level = play_wave_bit;
        play_wave_phase = 1;
    } else if (play_wave_phase == 1u) {
        level = (uint8_t)(play_wave_bit ^ 1u);
        play_wave_phase = 2;
    } else {
        if (!play_next_source_bit(&play_wave_bit)) return 0;
        level = play_wave_bit;
        play_wave_phase = 1;
    }

    ondra_set_tape_input(level);
    sn76489_tape_monitor_set(1, level);
    play_wave_remaining = TAP_HALF_WAVE_TSTATES;
    return 1;
}

int ondra_tape_file_play(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    if (!entry) {
        set_error("Neplatny TAP index");
        play_state = ONDRA_TAPE_ERROR;
        return 0;
    }
    if (!sd_file_entry_usable(entry)) {
        set_error(sd_file_entry_error(entry));
        play_state = ONDRA_TAPE_ERROR;
        return 0;
    }

    ondra_tape_file_stop();

    File file = SD.open(entry->path, FILE_READ);
    if (!file) {
        set_error("TAP nelze otevrit");
        play_state = ONDRA_TAPE_ERROR;
        return 0;
    }

    tape_info_t info;
    int ok = validate_tap(file, &info);
    file.close();
    if (!ok) {
        play_state = ONDRA_TAPE_ERROR;
        return 0;
    }

    play_file = SD.open(entry->path, FILE_READ);
    if (!play_file) {
        set_error("TAP nelze otevrit");
        play_state = ONDRA_TAPE_ERROR;
        return 0;
    }

    sd_copy_name(play_name, sizeof play_name, entry->name);
    play_file_open = 1;
    play_active = 1;
    play_pos = 0;
    play_total = play_file.size();
    play_stage = PLAY_NEED_BLOCK;
    play_source_mod = 0;
    play_byte_active = 0;
    play_raw_active = 0;
    play_wave_phase = 0;
    play_wave_remaining = 0;
    last_blocks = info.blocks;
    last_data_bytes = info.data_bytes;
    last_error[0] = '\0';

    play_update_transport_state();
    return 1;
}

int ondra_tape_file_is_playing(void) {
    return play_active && play_motor_on;
}

ondra_tape_state_t ondra_tape_file_state(void) { return play_state; }

int ondra_tape_file_progress_percent(void) {
    if (play_state == ONDRA_TAPE_FINISHED) return 100;
    if (play_total == 0) return 0;
    uint32_t percent = (uint32_t)((uint64_t)play_pos * 100u / play_total);
    return percent > 100u ? 100 : (int)percent;
}

int ondra_tape_status(machine_tape_status_t *status) {
    ondra_tape_state_t state = play_state;
    if (!play_name[0] || (state != ONDRA_TAPE_ARMED && state != ONDRA_TAPE_PLAYING &&
                         state != ONDRA_TAPE_FINISHED)) return 0;
    status->name = play_name;
    status->percent = ondra_tape_file_progress_percent();
    return 1;
}

void ondra_tape_motor_set(uint8_t on) {
    play_motor_on = on ? 1u : 0u;
    play_update_transport_state();
}

void PICOM8_Z80_FUNC(ondra_tape_advance)(uint32_t tstates) {
    if (!play_active) return;
    if (!play_motor_on) return;

    while (tstates) {
        if (!play_wave_remaining && !play_start_next_wave_phase()) {
            play_finish(last_error[0] ? ONDRA_TAPE_ERROR
                                      : ONDRA_TAPE_FINISHED);
            return;
        }

        if (tstates < play_wave_remaining) {
            play_wave_remaining -= tstates;
            return;
        }

        tstates -= play_wave_remaining;
        play_wave_remaining = 0;
    }
}

void ondra_tape_files_init(void) {
    if (sd_file_browser_scan("/ondra/tapes", "tap")) last_error[0] = '\0';
    else set_error(sd_card_last_error());
}

void ondra_tape_files_release(void) { sd_file_browser_release(); }

int ondra_tape_file_count(void) { return sd_file_browser_count(); }

const char *ondra_tape_file_name(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    return entry ? entry->name : "";
}

const char *ondra_tape_file_path(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    return entry ? entry->path : "";
}

uint32_t ondra_tape_file_size(int index) {
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    return entry ? entry->size : 0;
}

int ondra_tape_file_validate(int index) {
    last_blocks = 0;
    last_data_bytes = 0;
    const sd_file_entry_t *entry = sd_file_browser_get(index);
    if (!entry) {
        set_error("Neplatny TAP index");
        return 0;
    }
    if (!sd_file_entry_usable(entry)) {
        set_error(sd_file_entry_error(entry));
        return 0;
    }

    File file = SD.open(entry->path, FILE_READ);
    if (!file) {
        set_error("TAP nelze otevrit");
        return 0;
    }

    tape_info_t info;
    int ok = validate_tap(file, &info);
    file.close();

    if (!ok) return 0;
    last_blocks = info.blocks;
    last_data_bytes = info.data_bytes;
    last_error[0] = '\0';
    return 1;
}

int ondra_tape_file_last_blocks(void) { return last_blocks; }
uint32_t ondra_tape_file_last_data_bytes(void) { return last_data_bytes; }
const char *ondra_tape_file_last_error(void) { return last_error; }
