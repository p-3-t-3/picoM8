# SAPI-1 on picoM8 and raspiM8

SAPI-1 is available in the machine selector on Pico and Raspberry Pi.
The initial port provides configurable ARB-1 slots, ZPS-1 with MicroBASIC
and ZPS-2 with MIKOS and RAM-1. Its reference is the SAPI-1 webulator 1.0 RC1
in `~/Vyvoj/webulators/sapi1`.

## First start

Choose **SAPI-1**, then **Spustit SAPI-1**. The default ZPS-1
configuration boots the built-in MicroBASIC 2.4 without an SD card.
Type `PRINT 6*7` and Enter; the result is `42`.

![Host-rendered SAPI-1 boot and BASIC command](img/picom8_sapi1_boot.png)

The startup screen also provides **Sestava**, **Sloty** and **Klávesnice**;
Esc returns to the computer list. The last started setup is loaded from SD
before this screen appears.

The standard `picom8` profile automatically selects native microUSB or GPIO
USB (GP14/GP15), showing detection before the boot logo. The separate
Bobricius `picom8_rgb332` build uses its physical matrix keyboard and boots
without USB detection. Hold ALT for numbers; a long ALT press toggles the
F layer, where M opens the menu and SHIFT acts as Ctrl.

| Preset | ROM and working RAM | Boards in X1 onward |
| --- | --- | --- |
| ZPS-1 | MicroBASIC 2.4 on REM-1; 2 KiB RAM at 4000–47FF | JPR-1, AND-1, REM-1/A, DSM-1 |
| ZPS-2 | Monitor V4.0F + MIKOS V4.0H on REM-1; RAM-1 at 4000–FFFF | JPR-1, AND-1, REM-1/A, DSM-1, RAM-1 |
| MicroBASIC / JPR-1 RAM | MicroBASIC 2.4 1K variant on JPR-1; 1 KiB RAM at 2000–23FF | JPR-1, AND-1, empty, DSM-1 |

## Slots and board settings

Open the runtime menu with **Scroll Lock**, then choose **Slots**.
Select one of X1–X8, then **Board** to install, remove or move a board.
Selecting a board already installed elsewhere swaps the two slot contents.
Each available board instance can occupy one slot.

The inventory is JPR-1, AND-1, REM-1/A, REM-1/B, DSM-1 and RAM-1.
The two REM-1 instances have independent settings and images. Keyboards
connect to JPR-1 and do not occupy slots.

| Board | Settings |
| --- | --- |
| JPR-1 | 4/8 KiB ROM decode, combined ROM image, optional 1 KiB onboard RAM |
| AND-1 | Install/remove; fixed video RAM at 3800–3FFF |
| REM-1/A or B | RAM capacity 0–8 KiB, RAM window R-0…R-7, 2708/2716 EPROM type, row E and optional row F connection/window/image |
| DSM-1 | I/O base 10, 14, 18 or 1C |
| RAM-1 | Fitted capacity 0–48 KiB, S1/S2 jumpers |

An EPROM row image represents consecutive physical sockets. Unfilled bytes
read FF; a connected empty row still decodes its entire 8 KiB window.
Disconnect the row to release that address range. The 2708 setting has
row E; 2716 adds row F.

| RAM-1 S1/S2 | Decode window |
| --- | --- |
| 1 / 0 | 4000–FFFF, 48 KiB |
| 0 / 1 | 4000–BFFF, 32 KiB |
| 1 / 1 | 4000–7FFF, 16 KiB |
| 0 / 0 | 4000–DFFF, 40 KiB |

Only fitted RAM inside the selected window responds. Configurations must
contain JPR-1 and a reset ROM at 0000. Conflicting ranges are reported with
the board names and addresses; resolve them before applying. Removing
AND-1 leaves its display blank.

## Applying, cancelling and saving

Board, keyboard and ROM edits (**Sestava**, **Sloty**, **Klávesnice**) remain
pending while emulation is paused. **Použít změny** validates the setup and
stages all new ROM images before replacing the active configuration. It
cold-resets the machine and clears RAM. Validation, allocation and ROM-read
failures preserve the previous setup and running state.

Leaving the menu without applying discards pending configuration edits.
The ordinary shared **Reset** preserves RAM and rewinds the cassette.
Cassette insertion/ejection (**Kazeta**) and **Převinout kazetu** are
immediate media operations, independent of pending board edits.

**Obraz** cycles through **bílý**, **zelený** and **jantarový**, using Ondra's
monitor colours. Green is the default. The colour name and swatch appear
in the menu, alongside the shared scanline control. Colour changes apply
immediately and remain selected through resets and cancelled board edits.
This display preference lasts for the current session; saved setups contain
the board configuration.

The applied setup is remembered automatically: starting SAPI-1 from the
startup screen and every successful **Použít změny** write it to
`/sapi1/setup.cfg`, which the next start preselects. It stores slots, board
settings and ROM paths, not running RAM, CPU or cassette state. ROM files
must remain at their saved paths.

Saving writes and verifies a temporary file before replacing the old setup,
which becomes `setup.bak`. The backup is loaded if `setup.cfg` is absent.
Invalid saved data falls back to the default setup with a message. This
versioned, checksummed format is separate from the webulator's JSON/ESNAP
formats. Paths exceeding Pico's limit are rejected instead of truncated.

## SD files and keyboard

| Directory | Files |
| --- | --- |
| `/sapi1/roms` | `.rom`/`.bin`, 1 byte up to the selected 4/8 KiB JPR window, or up to 8 KiB per REM row |
| `/sapi1/tapes` | `.s1t` logical cassette images, version 1.0 |

ROM selectors also offer the built-in MicroBASIC 2K, Monitor/MIKOS and
MicroBASIC 1K images. Short images are padded with FF. SD ROM images use
heap memory only after selecting SAPI-1; a configuration exceeding Pico's
available heap is refused without replacing the running machine.

**ANK-1** is the default. Letters are uppercase; USB physical keys and Shift
select ASCII punctuation, which is translated to the original ANK-1 matrix
and its own Shift key. Enter, Backspace and Delete are mapped.

| Host key | ANK-1 control |
| --- | --- |
| F5 | INT auxiliary input |
| F6 | T auxiliary input |
| F7 | INT + T |
| F8 | RES: warm reset, preserving RAM and rewinding cassette |
| Scroll Lock | Emulator menu |

INT/T are active-low inputs read by the program, not direct CPU interrupts.
Holding F5/F6 holds the corresponding input; pressing both is equivalent to
F7. F8 resets once per press and retains the current ROM and board setup.
These four button mappings apply only to ANK-1. The menu's Reset action is
also available. On the Bobricius keyboard, switch to the F layer and use
T/Y/U/I for F5/F6/F7/F8. ANK-1's output latch controls the emulated 2 kHz
beeper; LED status overlays are not provided.

Choose **Consul ASCII** for monitor ROMs requiring that keyboard. For
Monitor V5, choose ZPS-2 and Consul, then load the webulator's combined
`monitor-v5.0e-mikos-v5.0.bin` or `monitor-v5.0f-mikos-v5.0.bin` into REM-1/A
row E, window 0. Both are 5120-byte images and need REM-1's 8 KiB row decode.

## Loading programs

For MicroBASIC 2.4, insert a `.s1t` through **Cassette**, then type `LOAD`
and Enter. The original ROM controls DSM-1, receives data through its UART
and stops the relay when finished. Type `RUN` to execute a BASIC program.

MicroBASIC 1K and 2K tapes use different absolute RAM addresses. Use the
matching variant; `sapi-hadej-microbasic2k.s1t` targets standard ZPS-1/2K.

For ZPS-2, insert `basic-v4.01.s1t`, enter `KL`, Enter and `Y` in MIKOS.
After loading, `G4400` and Enter starts BASIC EX. `PRINT 6*7` produces `42`.

Playback preserves S1T gaps and UART character timing relative to the 2 MHz
CPU. Only the active DSM cassette relay advances the transport. Data streams
through a 512-byte SD cache. Validation precedes cassette replacement; read
failures stop playback. Rewind/reset restarts the reference leader gap.

A [shared cassette overlay](tape-overlay.md) in the top-right corner shows
the loaded tape's name and consumed percentage, independently of SD read-ahead.

## Limits and verification

The port does not yet save cassette recordings, decode WAV input, provide
a DSM-1 virtual terminal or exchange ESNAP snapshots. Consul queues new
presses; host auto-repeat is not implemented for this keyboard. Individual
EPROM sockets are populated through combined row images.

Host tests run actual firmware for the three built-in presets, MicroBASIC
commands/editing, ZPS-1 cassette loading, MIKOS loading BASIC EX, and Monitor
V5.0E/F with Consul. Other checks cover nested menus, board moves, REM E/F
decoding, RAM-1 jumpers, MH 3214, delayed EI/HALT, renderer output, saved
configuration integrity and failed SD operations.

Run `make -C tools/host test-sapi1 test-sapi1-video test-sapi1-storage`. The default fixture
directory is `~/Vyvoj/webulators/sapi1`; override `SAPI1_REFERENCE` to use
another checkout. The boot image is `tools/host/.sapi1-test/boot.pgm`.
Reproduce assets with `python3 tools/import_sapi1_assets.py` followed by the
reference directory path.

## Pico performance

For actual hardware measurements, use the diagnostic firmware and follow
[the Pico profiling guide](pico-profiling.md). Its runtime menu reports sampled
CPU, bus/I/O, audio-timing and tape/device costs without a serial connection.

The menu's Load percentage measures the emulation core's work, including
CPU instructions, peripheral timing, input and video snapshots. Rendering
and display scanout run separately. At 50 frames per second, 83% represents
roughly 16.6 ms of work in a 20 ms frame budget.

Both cores are used, as with the Z80 machines: Core 0 executes the emulated
CPU and peripheral timing, while Core 1 renders video and runs the audio
output timer. An emulated CPU's dependent instruction stream stays on Core 0.

The shared 8080 decoder handles complete MOV and ALU opcode families directly,
uses an indexed register file, and calculates a packed flags byte through a
256-entry sign/zero/parity table. Control instructions share the main dispatch.
This implementation applies across SAPI-1 and PMD 85 software, with native
8080 flag semantics and instruction timings preserved. It is a candidate
for Pico measurement; correctness checks do not establish a speedup.

SAPI-1 and PMD 85 audio use CPU-clock countdowns, preserving the exact sample
timing without division after every instruction. Standard Pico builds also
[batch audio clock updates](audio-batch-evaluation.md) at sound boundaries and
frame ends. Hardware testing reported ZPS-2 at about 60% Load with beeps working.
Compare Load on hardware under the same preset and
workload; host benchmark timings do not predict the Pico percentage.

Hardware testing of a direct-page memory path combined with reduced audio
locking raised PMD 85-1/3 Load from 75%/83% to about 90%. That change was
reverted. Further performance changes need Pico measurements before retention.

Idle ROM instruction counts at the same emulated 2 MHz explain the observed
ZPS-1/ZPS-2 load gap. An instrumented host run, after ten emulated seconds
of startup, counted the following over one emulated second:

| Configuration | Instructions/s | Average emulated clocks/instruction |
| --- | ---: | ---: |
| ZPS-1 with MicroBASIC | 249,250 | 8.024 |
| ZPS-2 with MIKOS | 294,082 | 6.801 |
| ZPS-2 boards with MicroBASIC ROM | 249,250 | 8.024 |

Changing only the ROM on the ZPS-2 board setup reproduces the ZPS-1 counts.
Both idle runs had no tape-clock updates, tape-byte polls, transmitter
countdowns, I/O reads or interrupt-acknowledge callbacks. ZPS-2 executes
about 18% more instructions for the same emulated time; scaling a 75% load
by that ratio gives 88.5%, close to the reported 88%. Every instruction also
calls the audio advance routine. Pico timing measurements are still needed
to separate CPU dispatch, bus and per-instruction audio costs.

Run `make -C tools/host test-i8080-core test-beeper-timing test-sapi1 test-pmd85` to check
audio waveforms, fractional sample timing and both machines' firmware flows.

Hardware checks remain: startup, typing and Shift symbols, nested menus and
cancellation, apply/reset, saved setup after power cycling, cassette playback
and ANK-1 sound. Repeat on Pico and Pi HDMI/RGB222 VGA.

Build verification passed for both Pico environments (`picom8` and `picom8_rgb332`)
and both Pi display profiles. PMD 85 model/firmware tests and shared menu
and keyboard regressions passed after the shared 8080 update. The SAPI-1
firmware-flow suite also passed AddressSanitizer and UndefinedBehaviorSanitizer.
