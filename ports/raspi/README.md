# raspiM8

picoM8's machines (Ondra SPO 186, PMD 85-1/2/2A/3, SORD M5, MSX1, SAPI-1,
Sharp MZ-800) on a bare-metal
Raspberry Pi 3B+, without Linux, built on [Circle](https://github.com/rsta2/circle).

The machines, CPU cores, peripherals, video pipeline and menus are compiled
directly from the shared picoM8 sources (`../../src`).
raspiM8 only supplies the platform layer that picoM8 has for the RP2040 in
`src/platform`:

| picoM8 (RP2040)                  | raspiM8 (Circle)                                  |
|----------------------------------|---------------------------------------------------|
| `vga.c` — PIO+DMA XGA 1024×768   | `circle_vga.cpp` — HDMI/DPI XGA 1024×768, 8 bpp indexed palette, double buffered |
| TinyUSB / PIO-USB HID host       | `circle_usb.cpp` — Circle USB, raw boot-report handler |
| PWM on GP7/GP9, 31.25 kHz timer  | `circle_audio.cpp` — PWM on the 3.5 mm jack, same generator |
| SdFat over SPI                   | `circle_sd.cpp` + `compat/SD.h` — FatFs on the Pi's SD slot |
| `cart_flash` in XIP flash        | `circle_flash.cpp` — plain RAM                    |
| `rp2040_main.cpp`                | `kernel.cpp`                                      |

`src/compat/` stands in for the few Pico SDK and Arduino headers that the
shared code includes (`pico.h`, `pico/critical_section.h`, `hardware/pwm.h`,
`SD.h`, …).

## Cores

| Core | Role |
|------|------|
| 0 | Circle main core, all IRQs: USB keyboard, menus, rendering snapshots (picoM8's Core 1) |
| 1 | Emulation only, no interrupts (picoM8's Core 0) |
| 2 | HDMI scanout: scales the 320×256 framebuffer, flips on vsync |
| 3 | idle |

## Build

Needs the Arm GNU toolchain (`arm-none-eabi-gcc`, e.g. from Homebrew).
Circle is a submodule, fetched once from the picoM8 root:

```sh
git submodule update --init   # Circle, pinned to Step51.1.1
```

From PlatformIO (the IDE lists them under Project Tasks → Custom), run in
the picoM8 root:

```sh
pio run -t raspi              # -> ports/raspi/kernel8-32.img
pio run -t raspi_sdcard       # -> ports/raspi/sdcard-out/ (also downloads Pi firmware)
pio run -t raspi_selector_sdcard # -> ports/raspi/sdcard-selector-out/ (HDMI + VGA)
pio run -t raspi_clean
```

or the same with plain `make` / `make sdcard` / `make clean` in `ports/raspi`.

## SD card

Copy everything in `sdcard-out/` onto a FAT32 card. The same card holds the
machines' media, in the same directories as on picoM8:

```
/ondra/roms  /ondra/bins  /ondra/tapes
/pmd85/roms  /pmd85/modules  /pmd85/tapes
/sordm5/roms  /sordm5/carts
/msx1/roms    /msx1/carts
```

The built-in MSX firmware is the freely distributable C-BIOS, which runs
cartridges but does not contain MSX BASIC. Owners may place a 32 kB BIOS
dump from their own machine at `/msx1/roms/bios.rom`. SORD M5 likewise
accepts an 8 kB `/sordm5/roms/monitor.rom`. On Raspberry Pi these system
ROMs and cartridges occupy independent heap buffers, leaving the complete
64 kB emulated address space available as RAM.

PMD 85 selects a model at startup and uses the same directories for every
model: `/pmd85/roms/monit1.rom`, `monit2.rom`, `monit2A.rom`, `monit3.rom`
and `/pmd85/modules/basic1.rmm`, `basic2.rmm`, `basic2A.rmm`, `basic3.rmm`.
The first three monitors are exactly 4 KB; 85-3 requires 8 KB. Only 85-1
has a built-in fallback. 85-2A/3 support AllRAM and RAM writes beneath ROM;
85-3 uses its own video colour mode. The PMD runtime **Model** item stages
a model change until **Použít změny**, which resets on the emulation core.
See the [shared PMD instructions](../../README.md) for
the model table, BASIC startup, cassette loading and host regression checks.

User hardware tests confirm corrected tape loading on 85-2/2A/3, including
VLAK on 85-3 in compatibility mode for older hardware. The timed DSR path
provides real cassette-speed playback; 85-1 keeps its faster byte-loading
path. The 85-2A/85-3 support milestone is complete and accepted.

The shared file browser keeps Pico-sized defaults of 64 bytes per filename,
80 bytes per path and 64 entries. This build raises those limits to 256-byte
names, 320-byte paths and 512 entries. Menu rows are still shortened to the
320-pixel display width, but the Pi retains the complete name and opens the
correct file even when several long names share the same visible prefix.

`raspim8.cfg` in the root remembers the last machine you picked. picoM8
keeps that value in a watchdog register instead.

## Hardware

The [HAT pin-assignment document](../../docs/raspi-hat-pins.md) lists all
40 header pins, the tested VGA wiring, boot-time video selector, single-fire
joystick connector and proposed audio/I2C assignments, including reserved
and spare GPIOs.

- Raspberry Pi 3B+
- HDMI monitor. `config.txt` pins the output to XGA 1024×768 @ 60 Hz
  (DMT mode 16), matching Pico's integer scaling.
- USB keyboard
- 3.5 mm jack for sound
- Serial log on GPIO14/15 at 115200 Bd (optional)

As on picoM8, Scroll Lock opens the menu. A single confirmed machine reset is
available in the common Reset menu; Ondra has its own NMI menu item.

Both HDMI and RGB222 VGA use a 1024×768 display with an indexed, double-buffered
GPU framebuffer (virtual height 1536, 1.5 MiB). The full 320×256 machine/menu
view is 3×, giving a 960×768 image with 32-pixel side margins. MSX1 and SORD M5
also offer 4× zoom of their 256×192 active picture, filling the display.
Each computer's menu includes `Scanlines: Off/On`: the last repeated output
row is black at 3×/4×. Menus, the boot logo and the diagnostic pattern bypass
the effect. It defaults to Off, survives emulated machine reset, and resets
to Off on reboot. The logical framebuffer and RGB222/HDMI palettes are preserved.

## Atari/C64 joystick

The Pi HAT supports one passive single-fire joystick through a male DE9
connector: pins 1/2/3/4 are up/down/left/right, pin 6 is fire and pin 8 is
ground. They connect to BCM GPIO6/7/8/9/16 and GND respectively. Pins 5, 7
and 9 stay disconnected; no controller power is supplied. See the
[HAT wiring table](../../docs/raspi-hat-pins.md#joystick) for physical Pi header
positions. All five inputs use internal 3.3 V pull-ups and contacts to ground.
GPIO20 stays reserved for future fire 2.

SORD M5 combines the connector with its existing keypad/left-Alt joystick
controls. MSX1 exposes it as joystick 1 through its PSG, with joystick 2
disconnected and the second fire button unpressed. Ondra and PMD 85 continue
using keyboard controls. Independent second fire, powered autofire and other
controller types are deferred. Use Atari/C64 wiring on the HAT even when
running MSX1; the emulated machine does not change the physical pinout.

Rebuild with `pio run -t raspi_selector_sdcard` (or either standalone SD-card
target) and copy the updated boot files. A live joystick diagnostic now appears
on every boot, before the picoM8 logo, on both HDMI and VGA. It shows Up, Down,
Left, Right and Fire with their DE9/GPIO numbers; neutral must show no presses.
Check each direction, diagonals, fire, and fire held with a direction.
Press any keyboard key, including a modifier, and release it to continue to
the logo and machine selection. A key already held on entry must be released
before a fresh press can continue; the acknowledgement does not reach the menu.

No boot option is needed to enable the page. To skip it, append `joysticktest=0`
to the existing single line in `cmdline.txt`. If `videotest=1` is also present,
the video test runs first (Enter continues), followed by the joystick page
(any fresh key continues). Repeat on HDMI and VGA, then test a joystick-controlled
game on SORD M5 and MSX1. Physical joystick operation is not yet verified.

Host regression checks: `make -C tools/host test-joystick test-keyboard-hotkeys`.

## RGB222 VGA on Pi 3B+

The optional `vga222` build uses DPI through the 40-pin GPIO header and a
two-bit resistor DAC per colour. It uses the same RGB222 encoding and VDP
palette as the main Pico board. HDMI remains the default build and its
palette is unchanged. The GPIO transport is configured as RGB888, but only
the highest two bits of each channel are wired to the DAC.

| Signal | BCM GPIO | Header pin | VGA pin |
| --- | --- | --- | --- |
| Red, stronger bit | 27 | 13 | 1, through the stronger-bit resistor |
| Red, weaker bit | 26 | 37 | 1, through the weaker-bit resistor |
| Green, stronger bit | 19 | 35 | 2, through the stronger-bit resistor |
| Green, weaker bit | 18 | 12 | 2, through the weaker-bit resistor |
| Blue, stronger bit | 11 | 23 | 3, through the stronger-bit resistor |
| Blue, weaker bit | 10 | 19 | 3, through the weaker-bit resistor |
| Horizontal sync | 3 | 5 | 13, through a series resistor |
| Vertical sync | 2 | 3 | 14, through a series resistor |
| Ground | GND | e.g. 6 | 5, 6, 7, 8, 10 |

H/V sync are **separate**, negative-polarity signals for DMT 1024×768 at
approximately 60 Hz (65 MHz nominal pixel clock). There is no CSYNC combiner in this
profile. GPIO14/15 remain serial-console pins, and onboard jack audio uses
the Pi's internal audio GPIOs. Disconnect conflicting SPI/I2C GPIO hardware;
this profile is for a VGA/SVGA monitor, not a 15 kHz TV or SCART input.
Power off before changing wiring. Use colour DAC resistors and sync series
resistors; do not connect Pi 5 V to VGA signal pins.

### First hardware test

Run `pio run -t raspi_vga222_test`, or
`make -C ports/raspi -j8 sdcard-vga222-test`. Copy the contents of
`ports/raspi/sdcard-vga222-test-out/` to the FAT32 boot partition of the Pi
SD card, including its **config.txt and kernel8-32-vga222.img**. Back up the
card's existing boot files first. Machine media directories stay as above.

The image pauses on a test pattern before starting an emulator:

- Top: white, yellow, cyan, green, magenta, red, blue, black, left to right.
- Middle: all 64 RGB222 combinations, followed by four-level grey, red,
  green and blue ramps. Each ramp should have four distinct steps.
- Bottom: a checkerboard and an Enter prompt. A thin white outline encloses
  the logical image, centred at 960×768 inside the 1024×768 video signal.

Check that the monitor locks, the image is stable, the outline is visible,
grey stays neutral, primaries have the correct hue, and ramps are ordered
from dark to bright. If a primary ramp has swapped middle steps, check the
stronger/weaker bit wiring and resistor weights. The wiring and previous
800×600 mode were tested on Pi 3B+: the diagnostic pattern, all four emulators,
USB keyboard, menus and onboard audio worked. User hardware testing now
confirms XGA output and scanlines on both HDMI and RGB222 VGA, matching
the Pico's scanline appearance. On another board, check monitor lock,
all four image edges, both zoom modes, keyboard and audio. Repeat the diagnostic check on each DAC board;
analogue voltage levels still depend on the resistor network and GPIO drive.

Press **Enter** on the USB keyboard to continue to machine selection. This
test is enabled by `videotest=1` in the card's `cmdline.txt`; remove that
option to boot directly into picoM8. The normal VGA card target is
`pio run -t raspi_vga222_sdcard` (or `make -C ports/raspi sdcard-vga222`),
which writes `ports/raspi/sdcard-vga222-out/`. `pio run -t raspi_vga222`
builds only the VGA kernel. VGA and HDMI use separate kernels and app object
directories; `pio run -t raspi` still builds the HDMI kernel.

### Boot-time HDMI/VGA selector

Run `pio run -t raspi_selector_sdcard`, or
`make -C ports/raspi -j8 sdcard-selector`. This builds both display profiles
and collects them in `ports/raspi/sdcard-selector-out/`. Copy **all** contents
to the FAT32 boot partition after backing up the existing boot files. Keep
`config.txt`, `config-hdmi.txt`, `config-vga222.txt`, `kernel8-32.img` and
`kernel8-32-vga222.img` together; the selector configuration includes the
matching standalone profile and selects its kernel. Machine media and
`raspim8.cfg` use the same locations for both outputs.

| GPIO24 level at boot | Output | Kernel |
| --- | --- | --- |
| Low (switch open) | HDMI, 1024×768 @ 60 Hz | `kernel8-32.img` |
| High (switch closed) | RGB222 VGA, 1024×768 @ 60 Hz | `kernel8-32-vga222.img` |

Use **BCM GPIO24, physical header pin 18** as an input. Connect an external
10 kOhm resistor from pin 18 to GND (for example pin 20), and a switch or
jumper from pin 18 to 3.3 V (for example pin 17). The external pull-down
provides the HDMI default before the firmware runs; fit it even though the
configuration also requests an internal pull-down. No connection goes to 5 V.

Select the switch position with power off, then boot. Selection happens in
the Raspberry Pi firmware before Circle starts; changing the switch while
running does not change the output. Audio continues through the onboard
3.5 mm jack in either profile. The existing HDMI-only and VGA-only targets
remain available and do not consult the switch.

Both selector modes are hardware verified on Pi 3B+: GPIO24 connected to
GND selects HDMI, and connected to 3.3 V selects RGB222 VGA.

For validation on another board, boot once with the switch open and an HDMI monitor,
then power off, close the switch and boot with the VGA monitor. Check the
machine menu, all four emulators, USB keyboard and audio in both positions.
Add `videotest=1` to `cmdline.txt` for the diagnostic pattern (Enter continues)
and repeat each position.

For the XGA upgrade, copy the complete contents of `sdcard-selector-out/`
to the card root, including both kernels, `config.txt`, `config-hdmi.txt` and
`config-vga222.txt`. This keeps the firmware video mode and kernel framebuffer
dimensions in agreement. Existing machine media folders can stay on the card.

The conditional configuration uses the firmware's
[GPIO filters](https://www.raspberrypi.com/documentation/computers/config_txt.html#the-gpio-filter).

The firmware settings and GPIO mapping follow the Raspberry Pi documentation
for [DPI](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#display-parallel-interface-dpi),
[legacy display configuration](https://www.raspberrypi.com/documentation/computers/legacy_config_txt.html#lcd-displays-and-touchscreens)
and [boot-time GPIO setup](https://www.raspberrypi.com/documentation/computers/config_txt.html#gpio).
