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

SORD M5 and MSX1 currently have cartridge support without cassette playback;
they have no mounted-tape overlay. New cassette-capable machines can supply
the same status callback without implementing another renderer.

The overlay stays visible while an inserted tape is waiting or idle, and
shows 100% for two seconds at completion, then disappears. Rewind returns to
0% and shows the overlay again. Ejecting or stopping/removing
the cassette removes the overlay when the next machine frame is rendered.
Ondra's former timed playback-status label is replaced by this shared display.

Percentages follow consumed tape-file position, rather than the SD reader's
buffer position. SAPI-1 excludes the S1T container header and the two trailer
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
