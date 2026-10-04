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

- Raspberry Pi 3B+
- HDMI monitor. `config.txt` pins the output to 800×600 @ 60 Hz, which is
  picoM8's SVGA geometry.
- USB keyboard
- 3.5 mm jack for sound
- Serial log on GPIO14/15 at 115200 Bd (optional)

As on picoM8, Scroll Lock opens the menu. A single confirmed machine reset is
available in the common Reset menu; Ondra has its own NMI menu item.
