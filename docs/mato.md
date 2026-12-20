# Maťo on picoM8

Maťo (Štátny majetok Závadka, 1989) is a Slovak 8080 computer related to
the PMD 85-1. It is in the machine selector on Pico and Raspberry Pi.
Its reference is the Maťo webulator in `~/iCloud/Vyvoj/webulators/mato`;
picoM8 runs it on the PMD 85 board model (`src/machines/pmd85`, variant
`PMD85_VARIANT_MATO`) and the machine itself is `mato_machine.c`.

- 8080 at 2.048 MHz, 50 frames a second, with Maťo's video brake: READY =
  VIDEO xor WO, sampled in T2 of every bus cycle, so every read or write can
  wait one T-state depending on the clock phase. The 8080 core takes these
  waits from a table built from the webulator's machine-cycle list
  (`i8080_set_cycle_adjust()`); XCHG takes 4 T-states as in the webulator.
- Memory: RAM `0000–7FFF`, ROM 16 kB at `8000–BFFF`, video RAM `C000–FFFF`
  shown as 288×256 from bits 0–5 (bits 6–7, PMD 85 attributes, are ignored).
  After reset the ROM shows from `0000h` until the CPU first runs above
  `7FFFh`.
- 8255 at `F4–F7`: keyboard (PA columns, PB rows, EOL on PB7), PC0 tape out,
  PC1 buzzer, PC4 STOP, PC5 SHIFT, PC6 CNT, PC7 tape in.
- PMD 85 ROM module on the second 8255 at `F8–FB` (start it with `JOB`).

`make -C tools/host test-pmd85` runs both webulator ROMs (BASIC-G with an
EOL key press, and the games ROM) side by side with the webulator under
Node for 700 frames and compares PC, T-states and the screen after every
frame; it also loads a PMD 85 tape with `MGLD`.

## ROM

The built-in ROM is the webulator's `Mato-BASIC-G.rom` (monitor, BASIC-G
V2.1 and DEMO), so Maťo starts without an SD card. Runtime menu **ROM**
picks another 16 kB image from `/mato/roms` (for example the webulator's
`Mato-hry.rom` with SOLID SOFTWARE games); `/mato/roms/mato.rom` is used at
start when present. **Použít změny** applies the ROM with a cold reset.

## Keyboard

PC keys map by position, so the PC layout does not matter. Key positions
come from the ROM's own decoding table at `83F2h`, as in the webulator.

| PC | Maťo |
| --- | --- |
| letters | as on Maťo (QWERTZ: the key in the US Y position is Z); Shift gives lower case |
| digit row | digits; with Shift the Maťo symbols |
| `-` `=` / `[` / `;` `'` / `,` `.` `/` | `-` `\` / `@` / `;` `:` / `,` `.` `/` |
| Enter | EOL |
| Ctrl | CNT |
| arrows | ← → ↑ ↓ (Shift kept) |
| Backspace | ← |
| Home / End | BGNL (CNT+↑) / ENDL (CNT+→) |
| Insert / Delete | INST (CNT+M) / DELT (CNT+N) |
| F1–F10 | CNT+1 … CNT+0 |
| Esc | STOP |

## Tape

Runtime menu **Kazeta** takes PMD 85 tapes (`.pmd`, `.ptp`) from
`/pmd85/tapes`. Maťo stores the same bytes as a PMD 85 (a 14-byte header,
checksum, data block), but records them in its own pulse code instead of
PMD's 1200-baud Manchester: every bit is a high pulse and a low gap; one
unit high is 0, three units high is 1 (the unit is the monitor's delay
constant at `C07Ch`). A block starts with zeros and a 1, every byte is a 1
and eight bits, LSB first; the header block starts with the byte `55h`.
picoM8 drops the PMD leader and plays the bytes in that code on PC7.

The tape starts when the monitor's loader reads PC7 (`MGLD`) and stops at
the end of each file, like the webulator's AUTO; the next `MGLD` continues
with the next file. Recording (`MGSV`) is not emulated.

## Screen, sound and LEDs

Runtime menu **Obraz** cycles the screen colour: white, green, amber (the
webulator's colours). The buzzer is PC1, played straight as a level.

The status strip shows LEDs PC2 and PC3 (see [tape overlay](tape-overlay.md)).
They follow MAME's Maťo; the webulator draws no LEDs and calls PC2 unwired
and PC3 the tape polarity switch. The monitor toggles PC2 together with the
buzzer, so PC2 flickers while Maťo beeps.

## Picture

The machine selector shows `pictures/mato.png` once it exists; run
`python3 scripts/machine_images.py` after adding it.
