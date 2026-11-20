#include "pmd85_tape.h"
#include "pmd85.h"
#include "../../core/hot_sections.h"

#include <SD.h>
#include "sd_files.h"

#define STATUS_TXRDY 0x01u
#define STATUS_RXRDY 0x02u
#define STATUS_TXEMPTY 0x04u

static File tape_file;
static volatile int tape_open;
static uint8_t tape_ptp;            // 1 = .ptp kontejner s délkami bloků
static volatile uint8_t tape_end;   // blok s nulovou délkou nebo chyba čtení
static char tape_name[SD_FILE_NAME_MAX];
static volatile uint32_t tape_pos;  // pozice v souboru
static uint32_t tape_size;
static uint16_t block_left;         // .ptp: kolik bajtů bloku zbývá
static uint8_t usart_mode_pending = 1;
static uint8_t receiver_enabled;
static uint8_t signal_mode;
static uint8_t signal_armed;
static uint8_t status_seen;
static uint32_t status_gap;
static uint32_t half_clock;
static uint16_t pilot_left;
static uint16_t pause_left;
static uint8_t signal_level;
static uint8_t frame_half;
static uint8_t frame_byte;
static uint8_t frame_active;
static uint8_t leader_phase, leader_count;

#define TAPE_CPU_HZ PMD85_CPU_HZ
#define TAPE_HALF_HZ 2400u

// Vlastní blok bufferu: jeden IN 1E pak jen zřídka sáhne na SD.
static uint8_t buf[256];
static uint16_t buf_len;
static uint16_t buf_pos;

static int next_file_byte(uint8_t *value) {
    if (buf_pos >= buf_len) {
        int got = tape_file.read(buf, sizeof buf);
        if (got <= 0) return 0;
        buf_len = (uint16_t)got;
        buf_pos = 0;
    }
    *value = buf[buf_pos++];
    ++tape_pos;
    return 1;
}

// Je na pásce další bajt? U .ptp přitom přeskočí délku dalšího bloku.
static int tape_ready(void) {
    if (!tape_open || tape_end) return 0;
    if (!tape_ptp) return tape_pos < tape_size;

    while (block_left == 0) {
        uint8_t lo, hi;
        if (tape_size - tape_pos < 2u ||
            !next_file_byte(&lo) || !next_file_byte(&hi)) {
            tape_end = 1;
            return 0;
        }
        block_left = (uint16_t)(lo | (hi << 8));
        if (block_left == 0) {
            tape_end = 1;
            return 0;
        }
    }
    return 1;
}

static int tape_byte(uint8_t *value) {
    if (!tape_ready()) return 0;
    if (!next_file_byte(value)) {
        tape_end = 1;
        return 0;
    }
    if (tape_ptp) --block_left;
    return 1;
}

// A raw header has 16 FF, 16 00, 16 55, then 15 header/checksum bytes.
// Give the monitor time to print the header before the data block starts.
static void signal_header_byte(uint8_t value) {
    if (leader_phase == 3) {
        if (--leader_count == 0) { pause_left = 1200; leader_phase = 0; }
    } else if (leader_phase == 2) {
        if (value == 0x55u) {
            if (++leader_count == 16) { leader_phase = 3; leader_count = 15; }
        } else { leader_phase = 0; leader_count = 0; }
    } else if (leader_phase == 1) {
        if (value == 0 && leader_count < 16) ++leader_count;
        else if (value == 0x55u && leader_count == 16) { leader_phase = 2; leader_count = 1; }
        else { leader_phase = 0; leader_count = value == 0xffu; }
    } else if (value == 0xffu) {
        if (leader_count < 16) ++leader_count;
    } else if (value == 0 && leader_count == 16) {
        leader_phase = 1; leader_count = 1;
    } else leader_count = 0;
}

// Runs only while a tape plays; keep it in flash, out of the SRAM hot path.
__attribute__((noinline)) static void signal_next_half(void) {
    if (pilot_left) {
        signal_level = pilot_left & 1u;
        --pilot_left;
        return;
    }
    if (pause_left) {
        signal_level = pause_left & 1u;
        --pause_left;
        return;
    }
    if (!frame_active) {
        if (!tape_byte(&frame_byte)) { signal_level = 0; return; }
        frame_half = 0;
        frame_active = 1;
    }
    // 1200 baud Manchester, LSB first: start 0, eight data bits, two stop 1s.
    const unsigned bit_index = frame_half / 2u;
    const unsigned bit = bit_index == 0 ? 0 : bit_index <= 8
                       ? (frame_byte >> (bit_index - 1u)) & 1u : 1u;
    signal_level = (uint8_t)((frame_half & 1u) ? bit : !bit);
    if (++frame_half == 22) {
        frame_active = 0;
        signal_header_byte(frame_byte);
        if (tape_ptp && block_left == 0) pause_left = 1200;
    }
}

void PICOM8_I8080_FUNC(pmd85_tape_advance)(uint32_t tstates) {
    if (!signal_mode || !tape_open) return;
    if (status_gap < 0xffffu) status_gap += tstates;
    if (!signal_armed) return;
    half_clock += tstates * TAPE_HALF_HZ;
    while (half_clock >= TAPE_CPU_HZ) {
        half_clock -= TAPE_CPU_HZ;
        signal_next_half();
    }
}

uint8_t pmd85_tape_io_read(uint8_t port) {
    // Tape output is not modelled: the transmitter is always idle, including
    // after a load when the monitor polls TxEMPTY before returning.
    if (port & 1u) {
        if (signal_mode && tape_open && !receiver_enabled) {
            // Auto-play when the monitor enters its tight DSR edge loop.
            // Ordinary keyboard/serial polling must leave an inserted tape idle.
            if (!signal_armed && status_seen && status_gap < 64u) {
                signal_armed = 1;
                pilot_left = 7200; // three seconds of mark before the header
                half_clock = 0;
            }
            status_seen = 1;
            status_gap = 0;
            return (uint8_t)(STATUS_TXRDY | STATUS_TXEMPTY |
                             (signal_level ? 0x80u : 0));
        }
        return (uint8_t)(STATUS_TXRDY | STATUS_TXEMPTY |
                         (receiver_enabled && tape_ready() ? STATUS_RXRDY : 0u));
    }

    uint8_t value;
    return receiver_enabled && tape_byte(&value) ? value : 0xff;
}

void pmd85_tape_io_write(uint8_t port, uint8_t value) {
    if (!(port & 1u)) return; // Tape output is not implemented.
    if (usart_mode_pending) {
        // The monitors use asynchronous mode. A mode byte is not a command,
        // even when its stop/parity bits overlap the internal-reset bit.
        usart_mode_pending = 0;
    } else if (value & 0x40u) {
        usart_mode_pending = 1;
        receiver_enabled = 0;
    } else {
        // 85-2/2A/3 leave Rx disabled while polling the keyboard/serial port.
        // Only MGLD enables it; inserting a tape must not feed the keyboard.
        receiver_enabled = (value & 0x04u) != 0;
    }
}

void pmd85_tape_reset(int use_dsr) {
    signal_mode = use_dsr != 0;
    usart_mode_pending = 1;
    receiver_enabled = 0;
    pmd85_tape_rewind();
}

void pmd85_tape_rewind(void) {
    signal_armed = status_seen = signal_level = frame_active = 0;
    half_clock = pause_left = pilot_left = leader_phase = leader_count = 0;
    status_gap = 0xffffu;
    if (!tape_open) return;
    tape_file.seek(0);
    tape_pos = 0;
    tape_end = 0;
    block_left = 0;
    buf_len = 0;
    buf_pos = 0;
}

// .ptp pozná podle toho, že délky bloků navazují přesně až na konec
// souboru (nebo na blok s nulovou délkou). Jinak se soubor bere jako
// surová páska, stejně jako na webu.
static int looks_like_ptp(void) {
    uint32_t pos = 0;
    int blocks = 0;
    while (pos < tape_size) {
        uint8_t len_bytes[2];
        if (tape_size - pos < 2u || !tape_file.seek(pos) ||
            !sd_read_exact(tape_file, len_bytes, sizeof len_bytes))
            return 0;
        uint16_t len = (uint16_t)(len_bytes[0] | (len_bytes[1] << 8));
        if (len == 0) break;
        pos += 2u + len;
        if (pos > tape_size) return 0;
        ++blocks;
    }
    return blocks > 0;
}

const char *pmd85_tape_insert(const char *path) {
    pmd85_tape_eject();
    if (!sd_card_init()) return sd_card_last_error();

    tape_file = SD.open(path, FILE_READ);
    if (!tape_file) return "Soubor nelze otevřít";
    tape_size = tape_file.size();
    if (tape_size == 0) {
        tape_file.close();
        return "Prázdná páska";
    }

    uint8_t first;
    if (!sd_read_exact(tape_file, &first, 1)) {
        tape_file.close();
        return "Pásku nelze přečíst";
    }
    // Surová .pmd začíná leaderem 0xFF, kontejner délkou bloku.
    tape_ptp = (first != 0xffu) && looks_like_ptp();

    sd_copy_name(tape_name, sizeof tape_name, sd_base_name(path));
    tape_open = 1;
    pmd85_tape_rewind();
    return NULL;
}

void pmd85_tape_eject(void) {
    if (tape_open) tape_file.close();
    tape_open = 0;
    tape_name[0] = 0;
    tape_pos = 0;
    tape_size = 0;
    tape_end = 0;
    block_left = 0;
    buf_len = 0;
    buf_pos = 0;
}

int pmd85_tape_inserted(void) { return tape_open; }

int pmd85_tape_progress_percent(void) {
    if (!tape_open) return 0;
    if (tape_end || tape_pos >= tape_size) return 100;
    return (int)((uint64_t)tape_pos * 100u / tape_size);
}

int pmd85_tape_status(machine_tape_status_t *status) {
    if (!tape_open) return 0;
    status->name = tape_name;
    status->percent = pmd85_tape_progress_percent();
    return 1;
}
