// RGB222 wide rows: pack 640 pixels in place in two halves, then replay
// them as the rgbw PIO program does (OUT PINS 6, autopull at 30 bits,
// shift right) and compare with the source pixels.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vga_wide_pack.h"

int main(void) {
    static uint8_t line[640] __attribute__((aligned(4))), ref[640];
    srand(1);
    for (int round = 0; round < 200; ++round) {
        for (int i = 0; i < 640; ++i) ref[i] = line[i] = (uint8_t)rand();  // top bits too
        vga_pack_wide(line, 0);
        vga_pack_wide(line, 1);
        const uint32_t *w = (const uint32_t *)line;
        for (int i = 0, word = 0; word < 128; ++word) {
            uint32_t osr = w[word];
            for (int k = 0; k < 5; ++k, ++i, osr >>= 6)
                assert((osr & 63u) == (ref[i] & 63u));
        }
    }
    puts("PASS: RGB222 wide rows pack 640 pixels in place, 5 per word, in two halves");
    return 0;
}
