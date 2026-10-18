# raspiM8

picoM8's machines (Ondra SPO 186, PMD 85.1, SORD M5, MSX1) on a bare-metal
Raspberry Pi 3B+, without Linux, built on [Circle](https://github.com/rsta2/circle).

The machines, CPU cores, peripherals, video pipeline and menus are compiled
directly from the shared picoM8 sources (`../../src`).
raspiM8 only supplies the platform layer that picoM8 has for the RP2040 in
`src/platform`:

| picoM8 (RP2040)                  | raspiM8 (Circle)                                  |
|----------------------------------|---------------------------------------------------|
| `vga.c` — PIO+DMA SVGA 800×600   | `circle_vga.cpp` — HDMI 800×600, 8 bpp indexed palette, double buffered |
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

The shared file browser keeps Pico-sized defaults of 64 bytes per filename,
80 bytes per path and 64 entries. This build raises those limits to 256-byte
names, 320-byte paths and 512 entries. Menu rows are still shortened to the
320-pixel display width, but the Pi retains the complete name and opens the
correct file even when several long names share the same visible prefix.

`raspim8.cfg` in the root remembers the last machine you picked. picoM8
keeps that value in a watchdog register instead.

## Hardware

The [HAT pin-assignment document](../../docs/raspi-hat-pins.md) lists all
40 header pins, the tested VGA wiring, boot-time video selector and proposed
joystick/audio/I2C assignments, including reserved and spare GPIOs.

- Raspberry Pi 3B+
- HDMI monitor. `config.txt` pins the output to 800×600 @ 60 Hz, which is
  picoM8's SVGA geometry.
- USB keyboard
- 3.5 mm jack for sound
- Serial log on GPIO14/15 at 115200 Bd (optional)

As on picoM8, Scroll Lock opens the menu. A single confirmed machine reset is
available in the common Reset menu; Ondra has its own NMI menu item.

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

H/V sync are **separate**, positive-polarity signals for DMT 800×600 at
approximately 60 Hz (40 MHz pixel clock). There is no CSYNC combiner in this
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
  the logical image, centred at 640×512 inside the 800×600 video signal.

Check that the monitor locks, the image is stable, the outline is visible,
grey stays neutral, primaries have the correct hue, and ramps are ordered
from dark to bright. If a primary ramp has swapped middle steps, check the
stronger/weaker bit wiring and resistor weights. RGB222 VGA has been tested
on Pi 3B+: the diagnostic pattern, all four emulators, USB keyboard, menus
and onboard audio work. Repeat the diagnostic check on each DAC board;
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
| Low (switch open) | HDMI, 800×600 @ 60 Hz | `kernel8-32.img` |
| High (switch closed) | RGB222 VGA, 800×600 @ 60 Hz | `kernel8-32-vga222.img` |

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

The conditional configuration uses the firmware's
[GPIO filters](https://www.raspberrypi.com/documentation/computers/config_txt.html#the-gpio-filter).

The firmware settings and GPIO mapping follow the Raspberry Pi documentation
for [DPI](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#display-parallel-interface-dpi),
[legacy display configuration](https://www.raspberrypi.com/documentation/computers/legacy_config_txt.html#lcd-displays-and-touchscreens)
and [boot-time GPIO setup](https://www.raspberrypi.com/documentation/computers/config_txt.html#gpio).
