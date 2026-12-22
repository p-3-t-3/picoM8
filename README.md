# picoM8

Jedna deska, mnoho emulovaných osmibitů:
Ondra SPO 186, PMD 85, Maťo, SORD M5, MSX1, SAPI-1, Sharp MZ-800 a další budou přibývat.
Procesory, paměti, cartridge, zvukové čipy, obrazové procesory, periferie,
obrazová pipeline a menu jsou sdílené "součástky";
každý stroj definuje jejich propojení. Firmware běží na RP2040 s VGA
nebo na Raspberry Pi s HDMI či RGB222 VGA
(viz [raspiM8](ports/raspi/README.md)). Ondra a SORD M5 běží také jako
libretro jádra v RetroArchu, třeba na Odroidu GO Super
(viz [libretro](ports/libretro/README.md)).

Všechny stroje jsou v jedné binárce. Po zapnutí se zobrazí úvodní
animace picoM8, pak menu nabídne dostupné počítače (Ondra SPO 186,
PMD 85 (85-1/2/2A/3), Maťo, SORD M5, MSX1, SAPI-1 a Sharp MZ-800) a teprve vybraný
stroj se spustí.
Jiný stroj se vybere položkou „Restart picoM8“ v menu emulátoru;
naposledy vybraný stroj zůstává předvolený.

The machine list shows the selected computer's picture, name and CPU on
the right. The pictures are hand-drawn PNGs in `pictures/`, one per
computer named after the machine (`ondra.png`, `pmd85.png`, `mato.png`,
`sapi1.png`, `sordm5.png`, `msx1.png`, `mz800.png`), at most 148x102 pixels.
`python3 scripts/machine_images.py` turns them into
`src/platform/machine_images.c`: pixel for pixel, no scaling, transparent
pixels (alpha below 50 %) left as the black background, every other pixel
mapped to its nearest board colour and run-length coded; each build
includes only its board's set. Drawing with the RGB222 colours (each
component 0, 85, 170 or 255) shows exactly what the 64-colour board
draws; the script reports how many colours of each picture are off a
board's grid. `--preview` also writes `pictures/preview/rgb222.png` and
`rgb332.png`, the pictures at 3x exactly as each board shows them.

<p>
  <img src="docs/img/picom8_logo.png" width="320" alt="Úvodní animace picoM8">
  <img src="docs/img/picom8_vyber_pocitace.png" width="320" alt="Výběr počítače">
</p>

## Funkce

- SAPI-1: ZPS-1/MicroBASIC 2.4, ZPS-2/MIKOS and minimal JPR-1 presets;
  eight configurable slots, ANK-1/Consul keyboards, AND-1 display and DSM-1
  `.s1t` cassette loading. See [SAPI-1 setup and controls](docs/sapi1.md).
- Maťo: the PMD 85 board model with Maťo's memory map, keyboard, buzzer and
  video brake, built-in BASIC-G ROM, PMD 85 ROM modules and PMD 85 tapes
  played in Maťo's pulse code; checked frame by frame against its webulator.
  See [Maťo](docs/mato.md).
- Sharp MZ-800 (phase 1): MZ-800 and MZ-700 modes via SW1, GDG 320x200 /
  4 colours and MZ-700 text, SN76489 and 8253 sound, `.mzf` cassettes from
  `/mz800/tapes` with instant load or tape turbo. See [Sharp MZ-800](docs/mz800.md).

- kontrakt procesoru `src/cpu/cpu.h`, Z80 i i8080 pod ním;
- obrazová pipeline snapshot → Core 1 (`src/core/video.*`);
- rozhraní stroje `src/core/machine.h` a seznam strojů `src/core/machines.c`;
- Ondra SPO 186: sběrnice, porty, klávesnicová matice, obraz;
- PMD 85-1/2/2A/3: shared i8080, model-specific memory mapping, keyboard,
  video, monitor and BASIC module from SD; AllRAM on 85-2A/3;
- SORD M5: sběrnice, klávesnice, joystick, Z80 CTC, vestavěný BASIC-F,
  cartridge ze SD a přepínač PAL 50 Hz / NTSC 60 Hz;
- MSX1 (PAL): sloty přes 8255, klávesnice, zvuk AY-3-8910, vestavěný
  [C-BIOS](http://cbios.sourceforge.net/) a cartridge ze SD včetně MegaROM
  mapperů (Konami, SCC, ASCII8/16). MSX BASIC C-BIOS neobsahuje a původní
  MSX BIOS se šířit nesmí, takže kdo má vlastní stroj, položí si jeho BIOS
  na kartu do `/msx1/roms/bios.rom` — viz `docs/roms.md`;
- 8255 PPI, Z80 CTC, TMS9918A a AY-3-8910 jako samostatné periferie;
- Pico XGA 1024x768 output and USB HID keyboard,
  RGB222 i RGB332 zapojení podle desky;
- PWM zvuk (GP7, u desky s CSYNC GP9): vestavěný tón Ondry, cassette OUT,
  Melodik/SN76489 a dvoutónový PMD 85 beeper; AY-3-8910 pro MSX1 (tři
  kanály, šum, obálka) jde do stejného mixéru;
- vestavěná EPROM Tesla V5, takže stroj naběhne i bez SD karty;
- sdílené menu na VGA: úvodní animace, výběr stroje, runtime menu
  (Scroll Lock) s položkami stroje a společným resetem a restartem;
- Ondra: výběr EPROM profilu, BIN souboru a TAP kazety;
- PMD 85: výběr monitoru, ROM modulu a kazety ze SD v runtime menu; ROM
  MEGAmodul (stránky po 32 kB přes port 6Fh, obraz až 8 MiB), kazeta
  `.pmd`/`.ptp` přes USART 8251 a barevné atributy obrazu, vše podle
  webového emulátoru `pmd85`;
- sdílená SD vrstva (`src/platform/sd_files.*`) pro `/ondra/roms`,
  `/ondra/bins`, `/ondra/tapes`, `/pmd85/roms`, `/pmd85/modules` a
  `/pmd85/tapes`, `/mato/roms`, `/sordm5/roms`, `/sordm5/carts`, `/msx1/roms` a `/msx1/carts`,
  `/sapi1/...` a `/mz800/tapes`, včetně cache obrazů ve flash (EPROM
  Ondry, MegaROM MSX1); jeden výběr souborů pro všechna menu
  (`src/platform/sd_pick.*`: pevné řádky, řádky `SD` s velikostí, `!` u
  nepoužitelných souborů, chyba v podnadpisu) a výběr ROM/cartridge při
  startu (`boot_media`);
- hostitelský běh `tools/host`, který projde celou cestou stroj → CPU →
  snapshot → framebuffer i překlad HID reportu do matice.

Co ještě chybí, je v [docs/roadmap.md](docs/roadmap.md).

Mounted cassettes have a shared top-right overlay: a cassette icon followed
by `filename: 42%`. Ondra, PMD 85, Maťo, SAPI-1 and Sharp MZ-800 use their actual consumed tape
position, including rewind and completion. See [cassette overlay](docs/tape-overlay.md).

## Struktura

```
src/core/       rozhraní stroje, seznam strojů, sdílená RAM, obrazová pipeline
src/cpu/        jeden adresář na procesor (z80, i8080) + inline adaptér
src/devices/    periferie sdílené mezi stroji (i8255, SN76489 a zvuk)
src/machines/   jeden adresář na stroj, včetně jeho položek menu
src/platform/   RP2040: smyčka a jádra, VGA, USB, SD, menu, zkratky
tools/host/     běh strojové vrstvy na počítači
```

## Tři rozhodnutí, na kterých to stojí

**Procesor se váže při překladu stroje.** V binárce je Z80 i i8080, ale
soubory stroje includují adaptér svého procesoru
(`cpu/z80/z80_adapter.h`, `cpu/i8080/i8080_adapter.h`), který dodá funkce
kontraktu `cpu.h` jako `static inline`. Z `cpu_step()` tak v horké smyčce
zbude přímé volání jádra. Běhová tabulka ukazatelů na funkce by stála
nepřímé volání na každou instrukci, a právě to dělá z Cortexu-M0+ úzké
hrdlo. Ukazatel na funkci je jen jednou za snímek (`run_frame`).

**Běží vždy jen jeden stroj.** Proto mají všechny stroje jednu 64 kB
`machine_ram`, jedno FIFO vzorků zvuku a jeden framebuffer. Paměť, kterou
potřebuje jen jeden stroj (seznamy souborů na SD, ROM modul PMD 85,
snapshot buffery obrazu), se alokuje až po výběru stroje. Jiný stroj
znamená restart Pica, takže halda se nefragmentuje.

**Emulace a kreslení jsou oddělené.** Na Picu Core 0 ohlašuje dokončený
snímek přes `video_publish()` a Core 1 jej kreslí přes `video_consume()`.
Ondra a PMD 85 používají snapshoty obrazového stavu. TMS9918 pro SORD M5
a MSX1 se kvůli RAM kreslí přímo z živé instance VDP; publikování snímku
slouží jen jako signál. Emulace na renderer nečeká a nevyzvednuté snímky
se zahazují. Rozdělení jader na Pi popisuje [raspiM8](ports/raspi/README.md).

Pozor při psaní `render()` pro nový stroj: framebuffer je jen jeden a VGA DMA
z něj čte průběžně, i zatímco se do něj kreslí. Každý pixel se proto smí za
snímek zapsat **jen jednou** — nejdřív smazat řádek (`memset`) a pak do něj
nakreslit obsah nejde. Rozsvícené body by na okamžik zhasly, a když DMA
takový řádek zrovna čte, obraz drobně „zajiskří“ jako rušená televize
při souběhu kreslení a scanoutu. Okraje mimo obraz stroje se kreslí zvlášť,
obsah se zapisuje rovnou.

## Překlad

Zapojení obrazu, zvuku i klávesnice je věc desky a vybírá se prostředím.

| prostředí | barva | sync | zvuk | klávesnice |
| --- | --- | --- | --- | --- |
| `picom8` | RGB222 na GP0–5 | kombinovaný GP6 (VGA 13) | PWM GP7 | native USB first, then PIO-USB GP14/15 |
| `picom8_rgb332` | RGB332: B GP0–1, G GP2–4, R GP5–7 | CSYNC GP8 | PWM GP9 | Bobricius physical matrix keyboard; no USB detection |

The standard `picom8` profile uses automatic keyboard detection, probing each port for up to four seconds,
starting with native USB. It selects a port only after a supported USB HID
boot keyboard enumerates; no keypress is needed. A status screen appears
before the logo with both results, the active port, remaining time and USB
enumeration state. The selected result stays visible for one second.
Without a keyboard, detection keeps alternating ports and waits before
booting. After unplugging a selected keyboard, probing resumes in the
background, so it can be moved between ports. A mounted keyboard keeps its
port selected; only one controller runs at a time. Hubs and non-boot HID
keyboards retain the existing limitations. Existing wiring and keyboard
power requirements are unchanged. The Bobricius `picom8_rgb332` profile
uses its physical matrix keyboard and boots directly without USB detection.

Build with `pio run` or `pio run -e picom8`; flash
`.pio/build/picom8/firmware.uf2`. For RGB332, build with
`pio run -e picom8_rgb332` and flash `.pio/build/picom8_rgb332/firmware.uf2`.
On hardware, verify native-only,
GPIO-only, both connected (native wins at startup), no keyboard followed by
late connection, and moving the keyboard between ports. Check the status
screen and logo sequence, menu keys, video stability and emulator input
after several retries. The probe timeout can be tuned with
`PICOM8_USB_PROBE_MS` in the build flags.

RGB222 používá dvoubitové kanály. Deska RGB332 má osmibitový rezistorový
DAC se třemi bity pro červenou a zelenou, dvěma pro modrou a jedním
pinem pro sync. Palety strojů jsou na profilu nezávislé — píšou se
ve 24 bitech přes `VGA_RGB()` a kvantizaci řeší `src/platform/vga_color.h`.
Pico's 1024x768 mode uses negative sync by default. If a board requires
inverted composite sync, set `PICOM8_VGA_SYNC_INVERT=1` in its profile.

Pico video uses progressive 1024x768 near 60 Hz with
[VESA DMT 0x10 timings](https://github.com/torvalds/linux/blob/master/drivers/gpu/drm/drm_edid.c):
65 MHz nominal pixel clock, 1344 clocks per line and 806 lines per frame.
At the existing 240 MHz system clock, the shared PIO divider gives a
calculated 65.015873 MHz pixel clock and 60.0185 Hz refresh. USB PIO keeps
its existing system clock and resources. The framebuffer remains 320x256.
The full machine/menu view is 3x (960x768, with 32-pixel side margins).
The margins show the machine's border colour, as on the Pi: chained DMA
adds 8 border pixels on each side of every row (3x: 24 output pixels,
the outer 8 stay black); menus and scanline gaps keep them black.
MSX1 and SORD M5 can switch between that bordered view and 4x zoom, which
fills 1024x768 with their 256x192 active picture. The Sharp MZ-800's 640x200 mode is
scanned in pixel pairs of 2 + 1 XGA pixels (its own PIO program), as wide
as the 3x view and with every edge on the XGA pixel grid. Pi HDMI and RGB222 VGA
use the same XGA resolution and 3x/4x views, configured through firmware
DMT mode 16 and a double-buffered 8-bit GPU framebuffer.

The PIO source and its generated header are `src/platform/vga.pio` and
`vga.pio.h`. Regenerate the header with the installed Pico `pioasm` tool
after changing the source. `make -C tools/host test-scanlines` checks the
assembled sync/pixel cycles, centering, porches, integer scaling and menus.
It also runs the real RGB register-loading sequence against an autopull/FIFO
model and checks complete pixel lines, including setup after restarting.
User hardware testing confirms XGA output and scanlines on Pico and on
both Pi HDMI and RGB222 VGA outputs, with matching scanline appearance.

Pi builds show a live joystick diagnostic before the boot logo. All four
directions and Fire are visible with their contact states and DE9/GPIO labels.
Press and release any keyboard key to start picoM8. See `ports/raspi/README.md`
for the connector wiring, diagnostic checks and optional boot-page bypass.
When checking another board, verify 1024x768 near 60 Hz, all
four picture edges remain visible, both zoom modes and scanlines work,
and keyboard/audio/tape remain stable while running each machine.

The Bobricius RGB332 build scans its physical 6×6 keyboard matrix: columns
GP20, GP21, GP22, GP26, GP27, GP28; rows GP15, GP17, GP14, GP16, GP18, GP19.
Its GPIO USB host is excluded, leaving GP14/GP15 for the matrix. The native
USB host and USB detection screen are also excluded from this build.

The physical keyboard provides three layers:

| Layer | Activation | Keys |
| --- | --- | --- |
| Base | Normal | Letters, period, Enter, Backspace, Space, arrows |
| FN | Hold ALT | Numbers and symbols |
| F | Hold and release ALT alone for at least 600 ms | F1–F12, Esc, Tab, symbols; M opens the menu |

The GP25 LED indicates the F layer. In that layer, SHIFT acts as Ctrl and
M emits Scroll Lock without needing SHIFT. Hold ALT alone again to return
to the base layer. Host PS/2 and fixed-port USB profiles remain removed.

`make -C tools/host test-matrix-keyboard` verifies matrix scanning,
debouncing, layer selection and the menu shortcut on the host.

SD karta používá SPI1: SCK GP10, MOSI GP11, MISO GP12, CS GP13. ROM profily
Ondry patří do `/ondra/roms` jako dvojice `jmeno_a.rom`/`jmeno_b.rom`; BIN
soubory patří do `/ondra/bins`; TAP kazety patří do `/ondra/tapes`. Po výběru
Ondry firmware ukáže výběr EPROM a po deseti sekundách bez klávesy pokračuje
s výchozí volbou.

Ondra BIN files with a start block warm-reset the machine (RAM is kept, like
the RESET button before loading from tape) and run the
selected monitor for 50 emulated frames before applying the BIN and jumping
to its start address. This initializes video, stack and system variables when
switching between games. Data-only BIN files keep the current CPU, tape and
peripheral state, using the loader's existing RAM mapping behavior.
BIN contents are staged before changing the machine, so malformed files and
SD read failures preserve the running program. Overlapping blocks retain their
last write, and addresses outside BIN blocks keep their initialized contents.
`make -C tools/host test-ondra-bins` checks these cases and sequential game
loads against the five ROM sets in the adjacent webulator checkout.

PMD 85 opens a model selector at startup. All four models share
`/pmd85/roms`, `/pmd85/modules` and `/pmd85/tapes` on Pico and Raspberry Pi:

| Model | Monitor in `roms/` | Size | BASIC in `modules/` |
| --- | --- | --- | --- |
| 85-1 | `monit1.rom` | 4 KB | `basic1.rmm` |
| 85-2 | `monit2.rom` | 4 KB | `basic2.rmm` |
| 85-2A | `monit2A.rom` | 4 KB | `basic2A.rmm` |
| 85-3 | `monit3.rom` | 8 KB | `basic3.rmm` |

Only 85-1 has a built-in monitor fallback; the other models require their
correct-sized monitor on SD. BASIC is optional. On 85-1, type `BASIC G` to
start it; 85-2/2A/3 start the matching module automatically. Runtime **Model**,
**Monitor** and **ROM modul** selections apply through **Použít změny**.
Changing model or monitor cold-resets on the emulation core; changing only
the module resumes without a reset. Failed monitor reads preserve the
previous model/image. SD monitors occupy only their own 4/8 KB heap image;
the built-in monitor stays in flash, and modules still stream through a
4 KB SD window.

85-2A uses PC4 to switch the ROM at `8000–8FFF`/`A000–AFFF` to RAM. 85-3
uses PC5 for its 8 KB AllROM reset mirror and PC4 for the monitor overlay at
`E000–FFFF`. Both write RAM beneath ROM, including video RAM on 85-3.
Input-configured PC4/PC5 have pull-ups. 85-3 defaults to its existing colour
video mode; the other models retain the 85-1/2 colours.

Insert raw `.pmd` or block-based `.ptp` tapes from `/pmd85/tapes`, then use
`MGLD XX` and `JUMP ADDR`. Reset rewinds the tape. 85-1 retains byte USART
loading; 85-2/2A/3 use a CPU-timed 1200-baud DSR signal with automatic start
when the monitor enters its tape-read loop. UART receiver-enable handling
prevents the idle monitor's serial keyboard polling from consuming tapes.
Tape saving (`MGSV`) remains unimplemented.

PMD regression checks: `make -C tools/host test-pmd85`. They use the existing
sibling web emulator folder (`../pmd85`) as the ROM/module/tape fixture root;
override `PMD85_REFERENCE` with an absolute path if needed. Checks cover all
four real monitor/BASIC boots, HID-entered `POKE`, raw/PTP `MGLD`, EOF/rewind,
48 full-memory reference snapshots, paging, failed loads and menu reset
handoff. User hardware testing confirms working tape loading on 85-2/2A/3,
including VLAK loaded on 85-3 in compatibility mode for older hardware.
The later models play tapes at real cassette speed; 85-1 retains its faster
byte-loading path. The 85-2A/85-3 support milestone is complete and accepted.
Paging follows
the local web reference (`src/memory.js`, `src/systempio.js`) and the
[AllRAM hardware description](https://pmd85.borik.net/wiki/AllRAM).
The DSR cassette path uses the Manchester framing and timing documented in
[MAME's PMD cassette implementation](https://github.com/mamedev/mame/blob/master/src/lib/formats/pmd_cas.cpp).

Emulator hotkeys are shared by every machine. Scroll Lock opens the menu
without a modifier. Reset is available in the menu, and Ondra has a menu
NMI action. Esc, Ctrl and
F1–F12 remain available to the machines (PMD 85 uses F1–F12 as K0–K11).

| Zkratka  | Akce                                         |
|----------|----------------------------------------------|
| Scroll Lock | menu emulátoru (v menu Esc = zpět)           |

Stroj zkratky nevidí; filtruje je `usb_keyboard_input_get_machine_report()`.
To trigger Ondra's NMI, open the menu and select `NMI`; emulation resumes
with one NMI request. The common Reset menu offers a single confirmed machine
reset, without requesting power-on RAM initialization. Firmware may change
memory during its reset/startup routine, depending on the machine.
All interactive menus use the same compact, scrolling viewport, including
runtime menus, file/firmware selectors and reset/restart confirmations.
Long menus show the visible item range and keep the selection on screen.
Pause/Break and Print Screen map to MSX STOP. Scroll Lock is
consumed until release, while Esc remains the menu's back/close key.
Reset restores the machine's CPU/peripheral state; boot and firmware
replacement retain their separate power-on memory initialization.

Pico and Pi builds offer `Scanlines: Off/On` in the Scroll Lock menu of Ondra,
PMD 85, MSX1 and SORD M5. Select the row with Enter, then Esc to resume.
The effect blanks the last repeated output line of each source row:
the third copy at 3x, or the fourth at 4x. Every source row remains visible,
and image geometry and timing stay the same. Menus and the boot logo
remain unfiltered. Scanlines default to Off and survive an emulated
machine reset, but restarting/power cycling the device restores Off.

All machines share the same menu rules:

- After choosing a computer, its setup screens (PMD model, SAPI-1 setup,
  Ondra EPROM pair, MSX1 BIOS and cartridge, SORD M5 monitor and cartridge,
  MZ-800 switch SW1)
  wait for Enter; nothing starts by itself. Esc returns to the computer list.
- The last computer and each computer's last setup choice are remembered on
  the SD card (`/picom8/settings.cfg`; SAPI-1 keeps `/sapi1/setup.cfg`) and
  preselected after a reboot or power cycle.
- In the Scroll Lock menu, choices that need a reset or reload (model, ROMs,
  cartridges, BIN, SAPI-1 boards, MZ-800 SW1) are collected and take effect on
  **Použít změny**; its detail shows `beze změn`, `bez resetu` or `s resetem`.
  Leaving the menu with Esc discards them. Tape, snapshot and display
  options (Obraz, Zvětšení, Video, Scanlines) act immediately.
- Items follow one order: setup choices, Použít změny, media (Kazeta,
  Snapshot), display, Scanlines, machine actions (NMI), Reset and Restart
  picoM8.

Ondra supports webulator-compatible ESNAP 1.0 snapshots (`.esnap`).
Put files in `/ondra/esnaps/` on the SD card and choose `Snapshot` in Ondra's
Scroll Lock menu (`Uložit / načíst stav`). The submenu starts with `Uložit snapshot`,
followed by the saved files; select a filename to load it. Saving refreshes the
list, and Esc returns to the main menu. Save is available even before the first
snapshot exists. `Uložit snapshot` creates the first free
`ondra-0001.esnap` through `ondra-9999.esnap` in that folder. Existing files
are never overwritten. The previous OSN format is no longer supported.

ESNAP uses the machine-independent `EMUSNAP\0` container with little-endian
component blocks. Ondra schema 1 identifies `ondra-spo186`, variant `default`,
and stores CPU state, 64 KB RAM, 16 KB embedded ROM, machine latches,
64-bit CPU T-state/frame counters, SN76489 registers and Q0.32 phases, and
an optional paused UI hint. A paused snapshot stays in the menu until Esc.
Separate ROM files are not needed when loading. Optional JSON metadata is
skipped on Pico; native saves identify their producer as `picoM8`.

The required `CPU ` instance 0 block is 40 bytes: an 8-byte architecture
envelope (`Z80 `, state version 1, zero CPU flags) followed by the 32-byte
Z80 state. The former `CPUZ` block is no longer supported.

The loader checks machine identity, schemas, lengths, required components,
duplicates, per-block CRC32 and the whole-container CRC32 before replacing
machine state. Unknown optional components can be skipped; unknown required
components are rejected. Saves use a temporary file and read-back verification
before rename. Current Ondra schema 1 has no tape identity, position or decoder
state: stop playback/recording before saving; loading stops any current tape.
Future tape-state support is tracked in `docs/roadmap.md`.

`make -C tools/host test-ondra-menu` checks the real Snapshot submenu, including
empty folders, refreshing after saves, file selection, cancellation and errors.
`make -C tools/host test-ondra-snapshots` checks native import/export,
failure handling, exact fixed-point state, deterministic execution and Pi
display suspension. `make -C tools/host test-ondra-web-snapshots` also checks
interchange using the real ESNAP webulator sources at `../ondraspo186`
(override `ESNAP_REFERENCE` to use another checkout). Pico builds are the
first ESNAP firmware delivery; SD writes and keyboard/menu interaction need
verification on physical hardware.

Bity 6-7 každého bajtu videoRAM PMD 85 jsou barevný atribut šestice
pixelů. Položka „Obraz“ v menu přepíná, jak se atribut zobrazí — stejně
jako barva monitoru u Ondry: Barva 85-1/2 (zelená, žlutá, tyrkysová,
bílá), Barva 85-3 (zelená, červená, modrá, fialová) a monofosforové
Mono zelená / Mono šedá, kde atributy 2 a 3 místo barvy blikají.

```sh
pio run -e picom8                      # firmware
cd tools/host && make
./picoM8host wait:100 shot:boot.pgm             # vestavěná EPROM jako ve firmware
./picoM8host /path/to/Ondra_ViLi_v27_a.rom \
             /path/to/Ondra_ViLi_v27_b.rom \
             hid:05,02,8 hid:04,02,8 wait:20 shot:typed.pgm
python3 pgm2png.py boot.pgm typed.pgm
make docs-img                          # obrázky menu do docs/img
```

`tools/host/menushot` překládá skutečný `src/platform/menu.c` nad náhradou
VGA a USB a uloží obrazovku menu jako PPM (`./menushot logo|machines
soubor.ppm`); `pgm2png.py` převádí šedé PGM i barevné PPM.

Takt se nastavuje na jediném místě v `platformio.ini`
(`custom_picom8_sys_clock_khz`), pro jednorázový test ho přebije proměnná prostředí
`PICOM8_SYS_CLOCK_KHZ`. Musí být násobek 12 MHz kvůli PIO-USB; skript
`scripts/sys_clock.py` to hlídá.

## Sdílené jádro Z80

Sdílené jádro Z80 používá prefix `PICOM8_` a nastavení umístění horkého
kódu v `src/core/picom8_sections.h`. Jádro pochází ze
[Z80.js](https://github.com/DrGoldfire/Z80.js) (MIT, Copyright (c) Molly
Howell); atribuce je v `THIRD-PARTY.md`.

## Licence

Vlastní kód picoM8 je pod **MIT** (`LICENSE`). Cizí kód a znění jeho licencí
shrnuje `THIRD-PARTY.md`; původ obrazů ROM ve firmwaru, svolení k nim a
výměnu systémové ROM za soubor ze SD karty `docs/roms.md`.

Vestavěné systémové ROM slouží jako záloha, když na SD není použitelný obraz.
Každý stroj umí systémovou ROM vzít ze SD: MSX1 `/msx1/roms/bios.rom`,
SORD M5 `/sordm5/roms/monitor.rom`, PMD 85 `/pmd85/roms/monit1.rom`, Maťo
`/mato/roms/mato.rom`, Ondra
`/ondra/roms/*_a.rom` + `*_b.rom`. Ondra, MSX1 a SORD M5 nabízejí výběr ROM při startu. ROM lze vybrat také
v runtime menu (Scroll Lock). MSX1 s C-BIOS vyžaduje cartridge ze SD;
SORD M5 má jako vestavěnou cartridge BASIC-F.
