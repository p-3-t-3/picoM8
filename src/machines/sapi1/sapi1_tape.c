#include "sapi1.h"
#include <string.h>

static uint16_t word(const uint8_t *b) { return b[0] | ((uint16_t)b[1] << 8); }

static int validate(sapi1_reader_t read, void *ctx, uint32_t size,
                    uint32_t *start, uint32_t *progress_end) {
    uint8_t header[16], record[3];
    static const uint8_t guard[] = {13, 10, 26, 10};
    if (!read || size < 16 || !read(ctx, 0, header, 16) ||
        memcmp(header, "BS1TAPE!", 8) || header[8] != 1 || header[9] != 0 ||
        word(header + 10) < 8 || memcmp(header + 12, guard, 4)) return 0;
    uint32_t offset = 8u + word(header + 10);
    if (offset > size) return 0;
    *start = offset;
    uint32_t last_data = offset;
    unsigned last_length = 0;
    while (offset < size) {
        if (size - offset < 3 || !read(ctx, offset, record, 3) || record[0] > 1) return 0;
        offset += 3;
        last_length = 0;
        if (record[0]) {
            unsigned length = word(record + 1);
            if (length > size - offset) return 0;
            last_data = offset;
            last_length = length;
            /* Validate payload reads too; a failing SD read must not replace a tape. */
            uint8_t buffer[128];
            while (length) {
                unsigned n = length < sizeof buffer ? length : sizeof buffer;
                if (!read(ctx, offset, buffer, n)) return 0;
                offset += n;
                length -= n;
            }
        }
    }
    if (progress_end) {
        *progress_end = size;
        if (last_length == 275) {
            uint8_t block[275];
            if (!read(ctx, last_data, block, sizeof block)) return 0;
            uint8_t checksum = 0;
            for (unsigned i = 3; i < 272; ++i) checksum += block[i];
            /* MIKOS stops after the final block's checksum, without reading
             * its 10h/00h trailer. Keep those bytes in the transport, but do
             * not require them for progress to reach completion. */
            if (block[0] == 0x10 && block[1] == 0x10 && block[2] == 0x10 &&
                block[3] == 0x04 && checksum == block[272] &&
                block[273] == 0x10 && block[274] == 0)
                *progress_end = size - 2;
        }
    }
    return 1;
}

int sapi1_tape_validate(sapi1_reader_t read, void *ctx, uint32_t size, uint32_t *start) {
    return validate(read, ctx, size, start, NULL);
}

int sapi1_tape_attach(sapi1_reader_t read, void *ctx, uint32_t size) {
    uint32_t start, progress_end;
    if (!validate(read, ctx, size, &start, &progress_end)) return 0;
    sapi1->tape = (sapi1_tape_t){.read = read, .ctx = ctx, .size = size,
                              .start = start, .progress_end = progress_end};
    sapi1_tape_rewind();
    return 1;
}

void sapi1_tape_rewind(void) {
    sapi1_tape_t *t = &sapi1->tape;
    t->offset = t->start;
    t->remaining = 0;
    t->time = 0;
    /* The reference transport inserts a two-second leader when absent. */
    t->next = 0;
    if (t->read && t->offset < t->size) {
        uint8_t first[3];
        if (t->read(t->ctx, t->offset, first, 3)) {
            unsigned gap = first[0] == 0 ? word(first + 1) : 0;
            if (gap < 2000) t->next = (uint64_t)(2000 - gap) * (SAPI1_CPU_HZ / 1000);
        }
    }
    t->end_at = 0;
    t->noise = 1;
    t->ended = t->failed = 0;
}

void sapi1_tape_eject(void) { memset(&sapi1->tape, 0, sizeof sapi1->tape); }

int sapi1_tape_progress_percent(void) {
    if (!sapi1 || !sapi1->tape.read) return 0;
    const sapi1_tape_t *t = &sapi1->tape;
    uint32_t position = t->offset;
    if (position >= t->progress_end || t->start >= t->progress_end) return 100;
    if (position <= t->start) return 0;
    return (int)((uint64_t)(position - t->start) * 100u / (t->progress_end - t->start));
}

int sapi1_tape_byte(void) {
    sapi1_tape_t *t = &sapi1->tape;
    if (!t->read || t->failed || t->time < t->next) return -1;
    while (!t->remaining && t->offset < t->size) {
        uint8_t record[3];
        if (!t->read(t->ctx, t->offset, record, 3)) { t->failed = 1; return -1; }
        t->offset += 3;
        if (record[0] == 0) {
            t->next += (uint64_t)word(record + 1) * (SAPI1_CPU_HZ / 1000);
            if (t->time < t->next) return -1;
        } else t->remaining = word(record + 1);
    }
    if (t->remaining) {
        uint8_t value;
        if (!t->read(t->ctx, t->offset, &value, 1)) { t->failed = 1; return -1; }
        --t->remaining;
        ++t->offset;
        t->next += sapi1_char_cycles();
        return value;
    }
    if (!t->ended) { t->ended = 1; t->end_at = t->time; }
    /* Blank tape then deterministic noise lets historical timeout loops finish. */
    if (t->time - t->end_at < 30u * SAPI1_CPU_HZ) return -1;
    t->next = t->time + sapi1_char_cycles();
    t->noise = (t->noise * 1103515245u + 12345u) & 0x7fffffffu;
    return (int)((t->noise >> 16) & 255);
}
