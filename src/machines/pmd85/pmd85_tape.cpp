#include "pmd85_tape.h"

#include <SD.h>
#include "sd_files.h"

#define STATUS_TXRDY 0x01u
#define STATUS_RXRDY 0x02u
#define STATUS_TXEMPTY 0x04u

static File tape_file;
static volatile int tape_open;
static uint8_t tape_ptp;            // 1 = .ptp kontejner s délkami bloků
static uint8_t tape_end;            // blok s nulovou délkou nebo chyba čtení
static volatile uint32_t tape_pos;  // pozice v souboru
static uint32_t tape_size;
static uint16_t block_left;         // .ptp: kolik bajtů bloku zbývá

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

uint8_t pmd85_tape_io_read(uint8_t port) {
    // Tape output is not modelled: the transmitter is always idle, including
    // after a load when the monitor polls TxEMPTY before returning.
    if (port & 1u)
        return (uint8_t)(STATUS_TXRDY | STATUS_TXEMPTY |
                         (tape_ready() ? STATUS_RXRDY : 0u));

    if (!tape_ready()) return 0xff;
    uint8_t value;
    if (!next_file_byte(&value)) {
        tape_end = 1;
        return 0xff;
    }
    if (tape_ptp) --block_left;
    return value;
}

void pmd85_tape_rewind(void) {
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

    tape_open = 1;
    pmd85_tape_rewind();
    return NULL;
}

void pmd85_tape_eject(void) {
    if (tape_open) tape_file.close();
    tape_open = 0;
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
