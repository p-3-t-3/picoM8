# Cassette overlay

The upper-right corner shows a small cassette outline with two reels,
followed by the loaded filename and percentage: `Galaxie.tap: 42%`.
White text on black keeps it readable over any machine screen colour.

![Cassette overlay layout preview](img/picom8_tape_overlay.png)

The overlay is shared by both Pico board profiles and the Pi HDMI/RGB222
outputs. It is composed with each newly rendered machine frame, outside menus.

| Machine | Cassette formats |
| --- | --- |
| Ondra SPO 186 | TAP |
| PMD 85-1/2/2A/3 | PMD, PTP |
| SAPI-1 | S1T |
| Sharp MZ-800 | MZF, M12 |

SORD M5 and MSX1 currently have cartridge support without cassette playback;
they have no mounted-tape overlay. Their TMS9918A renderer already composes
rows through the overlay hooks, so a cassette for them only needs the same
status callback. New cassette-capable machines likewise need no renderer of
their own.

The overlay stays visible while an inserted tape is waiting or idle, and
shows 100% for two seconds at completion, then disappears. Rewind returns to
0% and shows the overlay again. Ejecting or stopping/removing
the cassette removes the overlay when the next machine frame is rendered.
Ondra's former timed playback-status label is replaced by this shared display.

Percentages follow consumed tape-file position, rather than the SD reader's
buffer position. Sharp MZ-800 counts waveform pulses up to the end of the
first data copy, where its ROM stops the motor; an instant load jumps there. SAPI-1 excludes the S1T container header and the two trailer
bytes of a recognized, checksum-valid final MIKOS block: the monitor finishes
loading without reading that trailer. The tape data itself is preserved.
Leaders and timed
gaps can hold the percentage steady while emulation continues.

Long filenames are shortened with `...` so the percentage always fits.
Truncation preserves UTF-8 character boundaries; the font renders supported
Czech accents and uses a fallback glyph for unsupported characters.

The machine renderer composes the screen and overlay together in a scratch
row before copying it to the live framebuffer. Scanout never sees the
underlying screen erase the overlay between redraws. Only rows intersecting
the overlay use the scratch buffer; other rows render directly as before.

Run `make -C tools/host test-tape-overlay` to check the icon, label, percentage,
position, long names, accents, clipping, flicker-free row composition,
completion timeout, rewind and removal after eject. The test
writes `tools/host/tape_overlay.ppm`, a layout preview from the real renderer.

## Machine LEDs

The bottom-right corner of the machine's picture shows its indicator LEDs
(at the bottom, where they cover the least of most screens; on SORD M5, MSX1
and MZ-800 that is the border):
a dot in the LED's colour while lit, a grey ring while dark, each with its
label. A machine lists its LEDs in `machine_iface_t` (`leds`, `led_count`)
and returns the lit ones as bits from `led_state()`, read once per rendered
frame from a latch the emulation already keeps.

| Machine | LEDs | Source |
| --- | --- | --- |
| Ondra SPO 186 | LED1 (green), LED2 (yellow) | port 0Ah bits 0 and 1, lit at 0 |
| SAPI-1 (ANK-1) | SHIFT (green), ERR (red) | ANK-1 output latch bits 5 and 7, lit at 1 |
| PMD 85 (all models) | PC2 (yellow), PC3 (red) | system PIO port C bits 2 and 3, lit at 1 |
| Maťo | PC2 (yellow), PC3 (red) | 8255 port C bits 2 and 3, lit at 1 (after MAME; see [Maťo](mato.md)) |

MicroBASIC lights SHIFT only during part of its keyboard scan, so SAPI-1
reports an LED lit at any time in a frame and keeps it on for three frames,
like the webulator's 60 ms afterglow. With the Consul keyboard there are no
ANK-1 lamps and nothing is shown.

On the PMD 85 the pins come from MAME (PC3 drives an LED on PMD 85 and
Mato, PC2 on Mato and shares the speaker level). The labels name the pins
and the colours are a guess until compared with a real machine. Monitors
2, 2A and 3 toggle PC2 with Shift+End (the ↘ key); `test-pmd85` checks that
and that both LEDs stay dark after boot.

The runtime menu item **LED** (only for machines with LEDs, next to
Scanlines) chooses when the LEDs appear; like Scanlines it lasts for the
session:

- **při změně** (default): for two seconds after any LED changes, so a short
  blink is still seen but a steady LED (Ondra often keeps one lit) does not
  cover the picture;
- **vždy**: always, lit or dark;
- **vypnuto**: never.

The cassette stays at the top with its full width. The host test
`test-tape-overlay` checks the LED position, colours, rings, the hold time,
the three modes and a long cassette name shown at the same time; `test-sapi1` checks that the LEDs
stay dark while MicroBASIC idles and SHIFT lights while a shifted key is held.
