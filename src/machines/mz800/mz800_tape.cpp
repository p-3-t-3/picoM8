// mz800_tape.cpp — MZ-700/800 cassette deck playing an .mzf file.
// ---------------------------------------------------------------------
// The ROM reads the physical waveform bit by bit through 8255 PC5, as in
// the webulator (mz800-cmt.js, mz800-tape-format.js). The waveform is
// generated on the fly from the file instead of a pulse table, so a 64 kB
// program needs a 256-byte buffer, not megabytes of pulses:
//
//   22000 short, 40 long, 40 short, 1 long        header tape mark
//   header (128 B + checksum), 1 long
//   256 short, header copy, 1 long
//   11000 short, 20 long, 20 short, 1 long        data tape mark
//   data (+ checksum), 1 long, 256 short, data copy, 1 long
//
// Every byte is a long sync pulse and 8 bits, MSB first. A pulse is HIGH
// then LOW: short 240/278 us = 0, long 470/494 us = 1. Checksum = 16-bit
// count of set bits, big endian.
//
// Motor: with PLAY pressed, a PC3 rising edge toggles the motor flip-flop
// and PC4 reads it back. The ROM (MOTOR, 069Fh) pulses PC3 up to ten
// times, then prints "PLAY" and waits for PC4 without pulsing again; on
// the real deck pressing PLAY then starts the motor. Inserting a tape is
// pressing PLAY:
//   - the ROM already asked for the motor (PC3 pulses with no tape):
//     the motor starts at once and loading begins;
//   - otherwise the motor stays off until the load command pulses PC3,
//     so a tape inserted early does not run past its start.
//
// Core 1 inserts and ejects from the menu while Core 0 is paused. Core 0
// reads the file as the ROM consumes the waveform.
#include "mz800.h"
#include "../../core/picom8_sections.h"

#include <SD.h>
#include <stdio.h>
#include <string.h>
#include "sd_files.h"

#define TAPE_HZ         3547000u
#define US(us)          ((uint32_t)(((uint64_t)(us) * TAPE_HZ + 500000u) / 1000000u))
#define SHORT_HIGH      US(240)
#define SHORT_LOW       US(278)
#define LONG_HIGH       US(470)
#define LONG_LOW        US(494)
#define LEAD_HEADER     22000u
#define LEAD_DATA       11000u
#define HEADER_SIZE     128u

// One step of the tape layout: a run of equal pulses or a data block.
typedef enum { STEP_SHORT, STEP_LONG, STEP_HEADER, STEP_DATA, STEP_END } step_kind_t;
typedef struct { uint8_t kind; uint16_t count; } step_t;

static const step_t layout[] = {
    { STEP_SHORT, LEAD_HEADER }, { STEP_LONG, 40 }, { STEP_SHORT, 40 }, { STEP_LONG, 1 },
    { STEP_HEADER, 0 }, { STEP_LONG, 1 },
    { STEP_SHORT, 256 }, { STEP_HEADER, 0 }, { STEP_LONG, 1 },
    { STEP_SHORT, LEAD_DATA }, { STEP_LONG, 20 }, { STEP_SHORT, 20 }, { STEP_LONG, 1 },
    { STEP_DATA, 0 }, { STEP_LONG, 1 },
    { STEP_SHORT, 256 }, { STEP_DATA, 0 }, { STEP_LONG, 1 },
    { STEP_END, 0 },
};

static File file;
static uint8_t inserted;
static char name[SD_FILE_NAME_MAX];
static char path[SD_FILE_PATH_MAX];
static uint8_t header[HEADER_SIZE];
static uint16_t header_sum, data_sum;
static uint32_t data_size;
static uint32_t total_pulses;           // to the end of the first data copy
static volatile uint32_t done_pulses;

// Transport and waveform state (Core 0).
static uint8_t motor_ff;                // motor flip-flop, PC3 toggles it
static uint8_t motor_wanted;            // PC3 pulsed while no tape was in
static uint8_t last_pc3;
static uint8_t ended;
static uint8_t level;                   // PC5
static int32_t remaining;               // T-states left in this half-pulse
static uint8_t current_one;             // current pulse is long
uint8_t mz800_tape_running;

// Position in the layout.
static uint8_t step;
static uint32_t step_left;              // pulses left (runs) or bytes left (blocks)
static uint8_t bit_index;               // 0 = sync pulse, 1..8 = data bits
static uint8_t byte_value;

static uint8_t buf[256];
static uint16_t buf_len, buf_pos;

static uint8_t popcount8(uint8_t v) {
    uint8_t n = 0;
    while (v) { v &= (uint8_t)(v - 1u); ++n; }
    return n;
}

static void update_running(void) {
    mz800_tape_running = (uint8_t)(inserted && motor_ff && !ended);
}

static uint32_t block_pulses(uint32_t bytes) { return (bytes + 2u) * 9u; }

// --- block bytes (Core 0) ---------------------------------------------
static uint8_t data_byte(uint32_t index) {
    if (buf_pos >= buf_len) {
        if (index == 0) file.seek(HEADER_SIZE);
        int got = file.read(buf, sizeof buf);
        buf_len = got > 0 ? (uint16_t)got : 0;
        buf_pos = 0;
        if (!buf_len) return 0;
    }
    return buf[buf_pos++];
}

// Byte number `index` of the current block, checksum included.
static uint8_t block_byte(uint32_t index) {
    int is_header = layout[step].kind == STEP_HEADER;
    uint32_t size = is_header ? HEADER_SIZE : data_size;
    uint16_t sum = is_header ? header_sum : data_sum;
    if (index == size) return (uint8_t)(sum >> 8);
    if (index == size + 1u) return (uint8_t)sum;
    return is_header ? header[index] : data_byte(index);
}

static void enter_step(void) {
    const step_t *s = &layout[step];
    bit_index = 0;
    if (s->kind == STEP_HEADER) step_left = HEADER_SIZE + 2u;
    else if (s->kind == STEP_DATA) {
        step_left = data_size + 2u;
        buf_len = buf_pos = 0;          // second copy re-reads from the start
    } else step_left = s->count;
}

// Next pulse: 1 = long, 0 = short, -1 = end of tape.
static int next_pulse(void) {
    for (;;) {
        const step_t *s = &layout[step];
        if (s->kind == STEP_END) return -1;
        if (s->kind == STEP_SHORT || s->kind == STEP_LONG) {
            if (step_left) { --step_left; return s->kind == STEP_LONG; }
        } else if (step_left) {
            uint32_t size = (s->kind == STEP_HEADER ? HEADER_SIZE : data_size) + 2u;
            if (bit_index == 0) {
                byte_value = block_byte(size - step_left);
                bit_index = 1;
                return 1;               // sync pulse before each byte
            }
            int one = (byte_value >> (8 - bit_index)) & 1;
            if (++bit_index > 8) { bit_index = 0; --step_left; }
            return one;
        }
        ++step;
        enter_step();
    }
}

static void rewind_waveform(void) {
    step = 0;
    enter_step();
    buf_len = buf_pos = 0;
    ended = !inserted;
    level = 1;
    current_one = 0;
    done_pulses = 0;
    remaining = 0;
    if (inserted) {
        int one = next_pulse();
        current_one = (uint8_t)one;
        remaining = (int32_t)(one ? LONG_HIGH : SHORT_HIGH);
    }
    update_running();
}

void PICOM8_Z80_FUNC(mz800_tape_advance)(uint32_t tstates) {
    remaining -= (int32_t)tstates;
    while (remaining <= 0) {
        if (level) {
            level = 0;
            remaining += (int32_t)(current_one ? LONG_LOW : SHORT_LOW);
            continue;
        }
        ++done_pulses;
        int one = next_pulse();
        if (one < 0) {
            ended = 1;
            level = 1;
            remaining = 0;
            update_running();
            return;
        }
        current_one = (uint8_t)one;
        level = 1;
        remaining += (int32_t)(one ? LONG_HIGH : SHORT_HIGH);
    }
}

// --- fast load (Core 0, from the ROM trap in mz800_bus.c) -------------
enum { STEP_DATA_LEAD = 9, STEP_FIRST_DATA = 13, STEP_AFTER_DATA = 14 };

int mz800_tape_fast_block(void) {
    if (!inserted || ended) return 0;
    if (step < STEP_DATA_LEAD) return 1;            // header not read yet
    if (step <= STEP_FIRST_DATA) return 2;          // first data copy not read yet
    return 0;
}

const uint8_t *mz800_tape_header(void) { return header; }
uint32_t mz800_tape_data_size(void) { return data_size; }

int mz800_tape_read(uint32_t offset, uint8_t *dst, uint32_t len) {
    buf_len = buf_pos = 0;                          // the waveform re-reads its buffer
    if (!file.seek(HEADER_SIZE + offset)) return 0;
    return file.read(dst, len) == (int)len;
}

static uint32_t pulses_before(uint8_t target) {
    uint32_t n = 0;
    for (uint8_t i = 0; i < target; ++i) {
        const step_t *s = &layout[i];
        if (s->kind == STEP_HEADER) n += block_pulses(HEADER_SIZE);
        else if (s->kind == STEP_DATA) n += block_pulses(data_size);
        else n += s->count;
    }
    return n;
}

// The ROM read a block without the waveform: continue after it. The motor
// keeps running until the ROM's own MSTOP stops it.
static void seek_step(uint8_t target) {
    step = target;
    enter_step();
    buf_len = buf_pos = 0;
    ended = 0;
    int one = next_pulse();
    current_one = (uint8_t)(one > 0);
    level = 1;
    remaining = (int32_t)(one > 0 ? LONG_HIGH : SHORT_HIGH);
    done_pulses = pulses_before(target);
    update_running();
}

void mz800_tape_skip_header(void) { seek_step(STEP_DATA_LEAD); }
void mz800_tape_skip_data(void) { seek_step(STEP_AFTER_DATA); }

// --- 8255 port C (Core 0) ---------------------------------------------
void mz800_tape_port_c(uint8_t value) {
    uint8_t pc3 = (value >> 3) & 1u;
    if (pc3 && !last_pc3) {
        if (inserted) motor_ff ^= 1u;
        else motor_wanted = 1;
        update_running();
    }
    last_pc3 = pc3;
}

uint8_t mz800_tape_port_c_inputs(void) {
    int motor = inserted && motor_ff;
    return (uint8_t)((motor ? 0x10 : 0) |
                     (motor && !ended ? (level << 5) : 0x20));
}

void mz800_tape_reset(void) {
    motor_ff = 0;
    motor_wanted = 0;
    last_pc3 = 0;
    rewind_waveform();
}

// --- menu (Core 1) ----------------------------------------------------
void mz800_tape_eject(void) {
    if (file) file.close();
    inserted = 0;
    motor_ff = 0;
    name[0] = path[0] = 0;
    total_pulses = 0;
    rewind_waveform();
}

const char *mz800_tape_insert(const char *new_path) {
    mz800_tape_eject();
    if (!new_path || !new_path[0]) return NULL;
    if (!sd_card_init()) return sd_card_last_error();
    file = SD.open(new_path, FILE_READ);
    if (!file) return "soubor nelze otevřít";
    uint32_t size = (uint32_t)file.size();
    if (size < HEADER_SIZE || !sd_read_exact(file, header, HEADER_SIZE)) {
        file.close();
        return "chybí hlavička MZF";
    }
    data_size = (uint32_t)header[0x12] | ((uint32_t)header[0x13] << 8);
    if (HEADER_SIZE + data_size > size) {
        file.close();
        return "MZF je kratší než hlavička";
    }
    header_sum = 0;
    for (unsigned i = 0; i < HEADER_SIZE; ++i) header_sum += popcount8(header[i]);
    data_sum = 0;
    for (uint32_t left = data_size; left;) {
        uint32_t n = left < sizeof buf ? left : (uint32_t)sizeof buf;
        if (!sd_read_exact(file, buf, n)) {
            file.close();
            return "chyba čtení MZF";
        }
        for (uint32_t i = 0; i < n; ++i) data_sum += popcount8(buf[i]);
        left -= n;
    }
    // The ROM stops the motor after the first good data copy, so the
    // progress bar ends there; the backup copy is read only after an error.
    total_pulses = LEAD_HEADER + 81u + 2u * block_pulses(HEADER_SIZE) + 2u + 256u +
                   LEAD_DATA + 41u + block_pulses(data_size);
    snprintf(path, sizeof path, "%s", new_path);
    sd_copy_name(name, sizeof name, sd_base_name(new_path));
    inserted = 1;
    motor_ff = motor_wanted;            // PLAY at the ROM's PLAY prompt
    motor_wanted = 0;
    rewind_waveform();
    return NULL;
}

int mz800_tape_inserted(void) { return inserted; }
const char *mz800_tape_name(void) { return inserted ? name : "žádná"; }
const char *mz800_tape_path(void) { return path; }

int mz800_tape_progress_percent(void) {
    if (!inserted || !total_pulses) return 0;
    if (ended) return 100;
    uint32_t pct = (uint32_t)((uint64_t)done_pulses * 100u / total_pulses);
    return pct > 100u ? 100 : (int)pct;
}

int mz800_tape_status(machine_tape_status_t *status) {
    if (!inserted) return 0;
    status->name = name;
    status->percent = mz800_tape_progress_percent();
    return 1;
}
