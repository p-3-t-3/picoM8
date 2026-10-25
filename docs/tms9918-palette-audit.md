# TMS9918 RGB222 palette audit

Software audit and hardware trial, 24 October 2026. **The light-red and
light-yellow trial values below are now applied to the RGB222 firmware.**
The original-palette columns preserve the baseline used for this audit.
Hardware comparison confirmed that the revised light red and light yellow
look better than the previous palette. They still do not exactly match the
original colours. The revised values are retained; the two green entries
continue to share one RGB222 colour.
The findings apply to the shared RGB222 palette used by Pico and Pi VGA,
for both SORD M5 and MSX1. Pi HDMI uses independent 24-bit palette entries.

![Reference, original RGB222 and two-colour trial](img/tms9918-palette-audit.svg)

## Findings

- The 24-bit reference in `src/devices/tms9918_hdmi_palette.h` agrees with
  TI table 2-3's TMS9928A/9929A component signals to within 1/255 per channel.
  Cyan's green is 235 in firmware versus 236 from directly rounding the
  table. This tiny difference does not explain the reported hue shift.
- 14 of the 16 original RGB222 entries match independent rounding of each
  channel to 0/85/170/255. Light blue and light red are adjusted to keep
  them distinct from dark blue and medium red respectively.
- **Light red (index 9)** was originally orange: `(255,170,85)` versus the
  reference `(255,121,120)`. Keeping it distinct as `(255,170,170)` produces
  a substantially smaller modelled perceptual error.
- **Light yellow (index B)** was originally pink: `(255,170,170)` versus the
  reference `(230,206,128)`. This is the closest point by independent RGB
  rounding, but its hue is poor. `(255,255,170)` is the closest of the 64
  choices under the CIEDE2000 comparison used here, although it is brighter.
- Medium and dark green already collapse to `(0,170,85)`. Gray is neutral
  but darkened from `(204,204,204)` to `(170,170,170)`. Those are remaining
  RGB222 limitations rather than an R/G/B channel-order error.
- Existing host checks pass for RGB222 packing/expansion and all 16 HDMI
  VDP entries. These establish software consistency, not measured output
  colour accuracy on the DAC and display.

## Two-colour hardware trial

| VDP index | Colour | Original RGB222 code / RGB | Trial code / RGB | Original → trial ΔE00 |
| --- | --- | --- | --- | --- |
| 9 | Light red | `0x39` / 255,170,85 | `0x3A` / 255,170,170 | 26.6 → 11.4 |
| B | Light yellow | `0x3A` / 255,170,170 | `0x3E` / 255,255,170 | 32.6 → 11.8 |

All other entries stay as they are. The trial retains the original
14 distinct opaque colours and preserves the two reds as separate entries.
It does not introduce dithering or affect the HDMI palette.

Blindly replacing every entry with its mathematical nearest perceptual
neighbour would collapse the dark/medium/light reds to one output and both
blues to one output. That trades away distinctions that games may need;
the two-entry trial avoids those additional collisions.

## Full comparison

RGB values below are nominal 8-bit display equivalents. ΔE00 is a relative
software comparison under an sRGB/D65 model; it is not a measurement of the
Pi/Pico hardware. The minimum column searches all 64 RGB222 choices for
each reference independently, with no requirement to preserve distinct
colours. The swatch trial above deliberately keeps light red distinct.

| Index | Colour | RGB reference | Original RGB222 code / RGB | Original ΔE00 | Independent minimum code / RGB | Minimum ΔE00 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Black | 0,0,0 | `0x00` / 0,0,0 | 0.0 | `0x00` / 0,0,0 | 0.0 |
| 2 | Medium green | 33,200,66 | `0x09` / 0,170,85 | 10.0 | `0x08` / 0,170,0 | 8.9 |
| 3 | Light green | 94,220,120 | `0x1D` / 85,255,85 | 10.0 | `0x1E` / 85,255,170 | 8.9 |
| 4 | Dark blue | 84,85,237 | `0x17` / 85,85,255 | 2.3 | `0x17` / 85,85,255 | 2.3 |
| 5 | Light blue | 125,118,252 | `0x27` / 170,85,255 | 11.0 | `0x17` / 85,85,255 | 10.7 |
| 6 | Dark red | 212,82,77 | `0x25` / 170,85,85 | 9.2 | `0x35` / 255,85,85 | 8.1 |
| 7 | Cyan | 66,235,245 | `0x1F` / 85,255,255 | 5.3 | `0x1F` / 85,255,255 | 5.3 |
| 8 | Medium red | 252,85,84 | `0x35` / 255,85,85 | 0.5 | `0x35` / 255,85,85 | 0.5 |
| 9 | Light red | 255,121,120 | `0x39` / 255,170,85 | 26.6 | `0x35` / 255,85,85 | 7.3 |
| A | Dark yellow | 212,193,84 | `0x29` / 170,170,85 | 9.5 | `0x29` / 170,170,85 | 9.5 |
| B | Light yellow | 230,206,128 | `0x3A` / 255,170,170 | 32.6 | `0x3E` / 255,255,170 | 11.8 |
| C | Dark green | 33,176,59 | `0x09` / 0,170,85 | 5.1 | `0x08` / 0,170,0 | 4.3 |
| D | Magenta | 201,91,186 | `0x26` / 170,85,170 | 6.7 | `0x26` / 170,85,170 | 6.7 |
| E | Gray | 204,204,204 | `0x2A` / 170,170,170 | 9.0 | `0x2A` / 170,170,170 | 9.0 |
| F | White | 255,255,255 | `0x3F` / 255,255,255 | 0.0 | `0x3F` / 255,255,255 | 0.0 |

Transparent index 0 resolves through the VDP backdrop rules and is not a
separate visible colour; its stored black entry is not a sixteenth opaque
colour.

## Method and limits

1. Capture the original RGB222 bytes from `src/devices/tms9918.c` before
   applying the trial, and decode
   red bits 5:4, green 3:2, blue 1:0 using ideal 0/85/170/255 levels. Verify
   the existing Pico/Pi VGA palette and scanout host test.
2. Read TI table 2-3, local `docs/TMS9918.pdf`, PDF page 26 (printed 2-17).
   Using the component-output columns, derive `R = Y + (R-Y) - 0.47`,
   `B = Y + (B-Y) - 0.47`, and
   `G = (Y - 0.299 R - 0.114 B) / 0.587`; clamp and scale to 8 bits.
3. Compare with the existing 24-bit RGB approximation. This interpretation
   assumes unity gain for the table's colour-difference signals. The
   TMS9918A itself outputs composite video; the table's component columns
   belong to TMS9928A/9929A. It does not specify one definitive modern sRGB
   palette for every TMS9918A/television combination.
4. Treat reference and nominal RGB222 outputs as sRGB, convert to CIELAB
   using a common D65 white, and evaluate CIEDE2000 with unit weighting.
   Check the formula against Sharma's first two published test pairs
   (2.0425 and 2.8615), then search all 64 output colours.

The DAC resistor ratios, GPIO drive impedance, monitor input levels,
gamma, white balance and original composite decoder can all change the
observed colours. The chart and error scores identify software choices
worth comparing; they do not replace a hardware colour measurement.
For the next visual comparison, use all 15 opaque VDP colours side by side,
with particular attention to the red and yellow pairs and neutral gray.

## Sources

- [TI TMS9918A/9928A/9929A data manual, table 2-3](https://www.cs.columbia.edu/~sedwards/papers/TMS9918.pdf#page=26).
- [CIEDE2000 implementation notes and published test data, Sharma/Wu/Dalal](https://hajim.rochester.edu/ece/sites/gsharma/ciede2000/).
- [W3C CSS Color 4, sRGB transfer function and colour conversions](https://www.w3.org/TR/css-color-4/).
