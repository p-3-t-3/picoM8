#ifndef PICOM8_TMS9918_HDMI_PALETTE_H
#define PICOM8_TMS9918_HDMI_PALETTE_H

#include <stdint.h>

// Keep every VDP index, including transparent and black, in its own slot.
#define TMS9918_HDMI_INDEX(color) ((uint8_t)(0xE0u + (color)))

// RGB approximation of TI's TMS9918A/9928A/9929A data manual, table 2-3:
// https://www.cs.columbia.edu/~sedwards/papers/TMS9918.pdf
// Decode the colour-difference outputs using their 0.47 neutral offset:
// R = Y + (R-Y - 0.47), B = Y + (B-Y - 0.47),
// G = (Y - 0.299*R - 0.114*B) / 0.587; clamp to the display range.
// Circle palette words have red in bits 0..7, green 8..15, blue 16..23.
static inline uint32_t tms9918_hdmi_rgba(unsigned color) {
    static const uint8_t rgb[16][3] = {
        {   0,   0,   0 }, {   0,   0,   0 },
        {  33, 200,  66 }, {  94, 220, 120 },
        {  84,  85, 237 }, { 125, 118, 252 },
        { 212,  82,  77 }, {  66, 235, 245 },
        { 252,  85,  84 }, { 255, 121, 120 },
        { 212, 193,  84 }, { 230, 206, 128 },
        {  33, 176,  59 }, { 201,  91, 186 },
        { 204, 204, 204 }, { 255, 255, 255 }
    };
    return (uint32_t)rgb[color][0] | (uint32_t)rgb[color][1] << 8 |
           (uint32_t)rgb[color][2] << 16 | UINT32_C(0xFF000000);
}

#endif
