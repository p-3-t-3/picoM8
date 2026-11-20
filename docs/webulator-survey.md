# Webulator survey for new picoM8 machines

Inspected on 2026-11-14. Reference sources: `~/Vyvoj/webulators`.
The initial comparison used a picoM8 working tree implementing
Ondra SPO 186, PMD 85, SORD M5 and MSX1. It is an
implementation survey, not a chronological changelog: the webulators root
is not a Git repository. SAPI-1 implementation followed the survey;
see [SAPI-1 setup and controls](sapi1.md) for the implemented scope.

PMI-80 and Hvězda were requested by webulator users. Their inclusion in
picoM8 is undecided and deferred; they are reference material, not entries
in the current implementation queue. SAPI-1 was selected for implementation.
IQ 151 and MZ-800/MZ-700 remain future candidates.

## Additional machines

| Machine | Reference directory | Implemented web hardware and software | Main porting work |
| --- | --- | --- | --- |
| Tesla PMI-80 | `pmi80/` | 8080 at 10 MHz / 9; 1 KiB RAM; 1 KiB monitor and second 1 KiB ROM socket; 8255; nine seven-segment digits; keypad and interrupt key; bundled EPROM/RAM programs | Reuse 8080/8255; add bus, keyboard mapping, CPU-timed LED persistence, ROM/program loading and menu |
| M4T 276 02 Hvězda | `hvezda/` | 8080 at 2.048 MHz; 2 KiB ROM; 1 KiB RAM; eight 5×7 LED characters; 8×5 keyboard; bit-banged serial line; TK-80 monitor, original terminal ROM and demo ROM | Add memory-mapped latches, mirrored address decoding, CPU-timed LED multiplexing and approximately 5 ms blanking; terminal mode also needs a serial peer |
| IQ 151 | `iq151/` | 8080 at 2 MHz; 32/64 KiB RAM; reset ROM overlay; 8255 keyboard; 8259 with 50 Hz IRQ6; VIDEO32/VIDEO64; BASIC 6; experimental GRAFIK, BASIC G and Intel HEX loading | Add shared 8259 and CPU interrupt-vector support; start with VIDEO32; resolve higher-resolution video before VIDEO64/GRAFIK |
| SAPI-1 | `sapi-1/` | 1.0 RC1; modular ARB-1 bus, JPR-1/8080/MH 3214, AND-1, REM-1, DSM-1 and ANK-1; default ZPS-1 with MicroBASIC 2.4 and 2 KiB RAM; expanded memory/MIKOS/BASIC EX configurations | Port a defined ZPS-1 configuration first, then additional boards/configurations; implement MH 3214 acceptance and DSM-1 serial/cassette behavior |
| Sharp MZ-800 / MZ-700 | `mz800/` | 1.0; Z80 at about 3.547 MHz; 64 KiB RAM; 16 KiB VRAM; GDG; 8255, 8253, Z80 PIO and SN76489; MZ-700 text mode; physical cassette loading/saving and ESNAP | Reuse Z80/8255/SN76489; add GDG, 8253, Z80 PIO, beam timing, bank switching and cassette transport; plan 640-pixel output |

`M4T/` contains hardware documentation, schematics, disassembly and the
original TK-80 work. The actual JavaScript emulator is `hvezda/`; these
directories represent one machine, not two additional emulators.

## Shared prerequisites

### 8080 interrupts

The initial review found these 8080 interrupt gaps. The SAPI-1 port now
implements delayed EI and a callback invoked only when the CPU can accept
an interrupt. General IQ/8259 CALL vectors remain future work:

- The original `src/cpu/i8080/i8080_core.c` enabled interrupts immediately on `EI`.
  The PMI-80/Hvězda reference core delays acceptance until after the next
  instruction. SAPI-1 also implements delayed enabling.
- The current API queues a single RST request. PMI-80's I key and Hvězda's
  RxD use a level-sensitive INT input, including deassertion before acceptance.
- IQ's 8259 supplies an 8080-mode CALL address on interrupt acknowledge.
  picoM8 currently masks vectors to `0x38` and uses RST timing; that cannot
  represent the IQ controller's general CALL vectors.
- SAPI-1's MH 3214 has its own priority and interrupt-disable latch. Model
  acknowledgment when the CPU accepts an interrupt, rather than clearing
  controller state merely because an interrupt was requested.

Scope shared-core extensions to the selected machine; interrupt features
needed only by the deferred trainers are not immediate tasks.
Retain the existing PMD 85 behavior. Use focused
host tests for EI/DI, HALT wakeup, held/released INT, accepted vectors and
controller acknowledgment. The webulators' interrupt tests provide
reference cases; do not introduce separate C CPU copies for each machine.

### Display and memory

The common framebuffer remains **320×256, one byte per pixel**, even though
the output signal is XGA. A larger output resolution alone does not preserve
more source pixels.

- PMI-80 and Hvězda have small LED displays and fit comfortably. Their web
  models integrate illumination using CPU cycles. Preserve that behavior
  when producing frame snapshots; sampling just the currently selected
  digit/row once per video frame would lose multiplexed content.
- SAPI-1 AND-1 renders 40×24 cells of 6×10 pixels: **240×240**, which fits.
  The DSM-1 virtual terminal is a separate display path to consider later.
- IQ VIDEO32 is **256×256** and fits. VIDEO64 and GRAFIK are **512×256**;
  GRAFIK also needs a separate **16 KiB** bitmap. The browser duplicates
  high-resolution scanlines vertically for presentation. Decide how Pico
  and Pi preserve these pixels before implementing those modes.
- MZ-800's **320×200** mode fits. Its **640×200** mode and MZ-700's
  **320×200** text raster need explicit coverage; the 640-pixel mode cannot
  be faithfully copied into the existing framebuffer.
- Reuse `machine_ram`, allocate extra device/video state only for the
  selected machine, and measure the actual Pico RAM/flash budget. The web
  implementations' floating-point display histories and cassette pulse
  arrays are reference behavior, not embedded memory layouts.

Keep the existing renderer rule: write each framebuffer pixel once per
render, because Pico scanout reads the same buffer concurrently.

### Integration points

Each port needs its own `src/machines/<machine>/` implementation and an
entry in `src/core/machines.c`, using the shared machine, video, keyboard,
menu, audio and SD interfaces. Also update the explicitly enumerated
sources in `ports/raspi/Makefile` and the appropriate host build targets.
Use the compile-time CPU adapters already used by existing machines.

Provide machine-specific SD directories and ROM/program selectors. Record
ROM provenance and attribution in `docs/roms.md` and `THIRD-PARTY.md` when
adding assets. The trainers' reference READMEs document author permissions
and their program catalogs supply names and control mappings.

## Current scope and candidate milestones

The following candidates are not an agreed implementation order:

- **IQ 151 VIDEO32 + BASIC 6**: monitor reset mapping, shared 8259,
   keyboard/IRQ6 and BASIC execution. Follow with VIDEO64, GRAFIK/BASIC G
   and validated Intel HEX loading after choosing a display strategy. Add
   the required 8080 interrupt support alongside this port.
- **SAPI-1 ZPS-1**: start from the reference default configuration rather
   than the complete browser board editor. Add DSM-1 `.s1t` loading,
   expanded configurations and other peripherals incrementally. Its AND-1
   display fits the current pipeline. Add the required 8080/MH 3214
   interrupt handling alongside this port.
- **MZ-800/MZ-700**: the largest port. Stage reset/mapping and firmware,
   video/peripherals, keyboard/audio, then `.mzf` pulse playback and recording.
   Preserve the hardware-derived timing model instead of replacing ROM
   cassette routines with direct memory injection.

**Deferred, undecided:** PMI-80 and Hvězda. Preserve the survey findings
for possible later use; do not schedule ports or trainer-specific shared
work until the user chooses to include them.

SAPI-1 now has its initial implementation, including editable slots and
ZPS-1/ZPS-2 presets. Physical hardware verification remains outstanding.

## Reference maturity and feature limits

- IQ's stable reference is phase 5.1. GRAFIK/BASIC G/HEX are experimental
  phases 6.0–6.2 with automated execution checks. VIDEO64 double-width
  character rendering is incomplete; audio and cassette are absent from
  the current reference. Invaders' browser playability remains unverified
  in its phase notes.
- SAPI-1 RC1 documents successful historical software flows but does not
  claim every ZPS-2 board. DSM-1 virtual terminal traffic is not baud-timed.
  Prefer logical `.s1t` playback first; a full WAV decoder can follow or
  recordings can be converted using the supplied host tool.
- MZ-800 currently excludes disk devices, joystick, 32 KiB VRAM expansion,
  WAV/CSW cassette input and exact VRAM contention. The supplied source
  supports `.mzf` input and `.mzf`/WAV recording output.

## Useful additions for existing picoM8 machines

The webulators now have machine-specific ESNAP schemas and implementations
for **SORD M5 and MSX1**, as well as Ondra. SAPI-1 and MZ-800 also implement
ESNAP. picoM8 already has a shared container and Ondra implementation in
the inspected working tree; those are a foundation for further codecs,
not automatic compatibility with other machines' snapshots.

Useful references:

- `sordm5/src/snapshot/SordSnapshot.js` and `sordm5/ESNAP_FORMAT.md`.
- `msx1/src/snapshot/MsxSnapshot.js` and `msx1/docs/ESNAP_FORMAT.md`.
- `sapi-1/src/persistence.js` and `sapi-1/ESNAP_FORMAT.md`.
- `mz800/src/MZ800Snapshot.js` and `mz800/ESNAP_FORMAT.md`.

Preserve each machine identity, variant, component schemas and device state
when adding compatibility. For example, the SAPI reference preserves a
partial DSM-1 transfer, while MZ-800 explicitly omits cassette position.

## Verification performed

Existing JavaScript tests were run directly from each reference directory,
without downloading dependencies or changing firmware:

| Reference | Command / coverage | Result |
| --- | --- | --- |
| PMI-80 | `node --test tests/pmi80.test.mjs` | 6/6 tests passed: monitor, keypad/RAM writes, reset, interrupt and bundled programs |
| Hvězda | `node --test tests/m4t.test.mjs` | 8/8 tests passed: monitor, blanking, keyboard/programs and terminal serial exchange |
| IQ 151 | Each of the 16 `test/*.mjs` scripts, including boot, interrupts, BASIC, graphics and HEX | 16/16 scripts passed |
| SAPI-1 | `node tests/run-all.mjs --quick` | Runner succeeded across 31 files; three fixture-dependent checks skipped because their environment variables were unset; long CPUTEST excluded by quick mode |
| MZ-800 | `node tests/run-all.js` | 48/48 test files passed; some historical tests conditionally use external fixtures |

These results establish usable software references. They do not establish
Pico performance, physical display fidelity or hardware compatibility.
