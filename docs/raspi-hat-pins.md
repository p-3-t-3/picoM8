# Raspberry Pi 3B+ HAT pin assignments

This document describes the RGB222 VGA, single-fire joystick, mono speaker,
HDMI/VGA selector and I2C expansion connections for the proposed raspiM8 HAT.

**GPIO numbers are BCM numbers. Header pins are physical positions on the
Pi's 40-pin J8 connector. They are not interchangeable:** GPIO12 is header
pin 32; header pin 12 is GPIO18.

## Assignment status

- **Tested:** RGB222 VGA with separate H/V sync; confirmed on Pi 3B+ with
  the diagnostic pattern and all four emulators.
- **Tested:** XGA 1024x768 output and scanlines on both Pi HDMI and RGB222
  VGA, confirmed by user hardware testing to match Pico's scanlines.
- **Tested:** GPIO24 boot-time HDMI/VGA selection with both kernels on one
  SD card; GND selects HDMI and 3.3 V selects RGB222 VGA on Pi 3B+.
- **Implemented, hardware validation pending:** five active-low inputs for
  a passive Atari/C64 joystick, mapped to SORD M5 and MSX1 joystick 1.
- **Planned:** proposed HAT assignments for speaker and
  software I2C. These are not yet implemented or confirmed on a HAT PCB.
- **Optional:** an expansion interrupt input, not required for the first board.
- **Reserved:** future fire 2, serial debugging and HAT identification; do not allocate
  these pins to other HAT functions.
- **Spare:** no assignment in this proposal.

VGA assignments must stay unchanged to match the tested wiring. The joystick
connector uses the common Atari/C64 single-fire pinout below. The complete
HAT PCB has not yet been validated.

## Quick list by function

| Function | BCM GPIO(s) | Physical header pin(s) | Status / order |
| --- | --- | --- | --- |
| VGA blue | GPIO10 + GPIO11 | 19 + 23 | Tested; weaker + stronger bit |
| VGA green | GPIO18 + GPIO19 | 12 + 35 | Tested; weaker + stronger bit |
| VGA red | GPIO26 + GPIO27 | 37 + 13 | Tested; weaker + stronger bit |
| VGA horizontal sync | GPIO3 | 5 | Tested; separate H sync |
| VGA vertical sync | GPIO2 | 3 | Tested; separate V sync |
| Joystick up | GPIO6 | 31 | Implemented input; hardware check pending |
| Joystick down | GPIO7 | 26 | Implemented input; hardware check pending |
| Joystick left | GPIO8 | 24 | Implemented input; hardware check pending |
| Joystick right | GPIO9 | 21 | Implemented input; hardware check pending |
| Joystick fire 1 | GPIO16 | 36 | Implemented input; hardware check pending |
| Future joystick fire 2 | GPIO20 | 38 | Reserved; not connected or configured |
| Mono speaker audio | GPIO12 | 32 | Planned PWM output to filter/amplifier |
| HDMI/VGA selector | GPIO24 | 18 | Tested boot-time input; low = HDMI, high = VGA |
| Expansion I2C SDA | GPIO4 | 7 | Planned software I2C |
| Expansion I2C SCL | GPIO5 | 29 | Planned software I2C |
| Expansion interrupt | GPIO17 | 11 | Optional input |
| Serial TX + RX | GPIO14 + GPIO15 | 8 + 10 | Reserved; Pi TX + Pi RX |
| HAT ID SDA + SCL | GPIO0 + GPIO1 | 27 + 28 | Reserved for identification EEPROM |
| Unassigned GPIOs | GPIO13, GPIO21, GPIO22, GPIO23, GPIO25 | 33, 40, 15, 16, 22 | Spare |

The five core HAT functions use **17 GPIOs**, including planned speaker and
I2C connections. GPIO20 is reserved for future fire 2; serial debugging and
HAT ID reserve another four. Six GPIOs remain outside those assignments:
five unassigned pins and GPIO17 for an optional interrupt.

## Complete 40-pin header list

Connector numbering follows the Pi J8 header, not the viewing orientation
of the HAT PCB. Check pin 1 and connector orientation before routing.

| Header pin | Signal | HAT use | Status |
| --- | --- | --- | --- |
| 1 | 3.3 V | Logic supply / pull-ups | Power |
| 2 | 5 V | Possible amplifier supply, subject to power budget | Power |
| 3 | GPIO2 | VGA vertical sync | Tested |
| 4 | 5 V | Same 5 V supply rail as pin 2 | Power |
| 5 | GPIO3 | VGA horizontal sync | Tested |
| 6 | GND | Common ground | Ground |
| 7 | GPIO4 | Expansion I2C SDA | Planned |
| 8 | GPIO14 | Serial TX, output from Pi | Reserved |
| 9 | GND | Common ground | Ground |
| 10 | GPIO15 | Serial RX, input to Pi | Reserved |
| 11 | GPIO17 | Expansion interrupt | Optional |
| 12 | GPIO18 | VGA green, weaker bit | Tested |
| 13 | GPIO27 | VGA red, stronger bit | Tested |
| 14 | GND | Common ground | Ground |
| 15 | GPIO22 | Unassigned | Spare |
| 16 | GPIO23 | Unassigned | Spare |
| 17 | 3.3 V | Same 3.3 V supply rail as pin 1 | Power |
| 18 | GPIO24 | HDMI/VGA selector | Tested |
| 19 | GPIO10 | VGA blue, weaker bit | Tested |
| 20 | GND | Common ground | Ground |
| 21 | GPIO9 | Joystick right | Implemented; hardware check pending |
| 22 | GPIO25 | Unassigned | Spare |
| 23 | GPIO11 | VGA blue, stronger bit | Tested |
| 24 | GPIO8 | Joystick left | Implemented; hardware check pending |
| 25 | GND | Common ground | Ground |
| 26 | GPIO7 | Joystick down | Implemented; hardware check pending |
| 27 | GPIO0 / ID_SD | HAT identification EEPROM SDA | Reserved |
| 28 | GPIO1 / ID_SC | HAT identification EEPROM SCL | Reserved |
| 29 | GPIO5 | Expansion I2C SCL | Planned |
| 30 | GND | Common ground | Ground |
| 31 | GPIO6 | Joystick up | Implemented; hardware check pending |
| 32 | GPIO12 | Mono PWM audio to filter/amplifier | Planned |
| 33 | GPIO13 | Unassigned; not reserved for a second audio channel | Spare |
| 34 | GND | Common ground | Ground |
| 35 | GPIO19 | VGA green, stronger bit | Tested |
| 36 | GPIO16 | Joystick fire 1 | Implemented; hardware check pending |
| 37 | GPIO26 | VGA red, weaker bit | Tested |
| 38 | GPIO20 | Future joystick fire 2 | Reserved; not connected |
| 39 | GND | Common ground | Ground |
| 40 | GPIO21 | Unassigned | Spare |

## Connection notes

### RGB222 VGA

- Join each colour's weaker and stronger bits through their respective
  weighted DAC resistors. The stronger bit uses the lower resistance.
- VGA connector pins: red 1, green 2, blue 3, horizontal sync 13,
  vertical sync 14. Connect the signal grounds appropriately.
- H and V use separate series resistors. This profile does not use CSYNC.
- DPI is configured for RGB888 transport; only the top two bits of each
  colour are connected. GPIO0/1 are not needed as DPI clock/data-enable
  outputs for this VGA circuit and remain reserved for HAT identification.
- GPIO2/3 cannot also serve as the normal hardware I2C bus while VGA is used.
- GPIO10/11 cannot also serve as SPI0 MOSI/clock, and GPIO18/19 cannot also
  serve as PWM audio in this wiring. The Pi's onboard SD slot is independent
  of these header SPI pins.

### Joystick

Use a **male DE9 on the HAT**, accepting the female plug of a passive
Atari/C64 single-fire joystick. These are connector pin numbers, not Pi
header positions; use the molded numbers and check the mirrored solder-side
view before wiring.

| DE9 pin | Function | BCM GPIO | Pi header pin |
| --- | --- | --- | --- |
| 1 | Up | GPIO6 | 31 |
| 2 | Down | GPIO7 | 26 |
| 3 | Left | GPIO8 | 24 |
| 4 | Right | GPIO9 | 21 |
| 5 | Not connected | — | — |
| 6 | Fire | GPIO16 | 36 |
| 7 | Not connected; no controller power | — | — |
| 8 | Ground | GND | e.g. 30 |
| 9 | Not connected | — | — |

Firmware configures the five signals as inputs with internal pull-ups to
3.3 V. Each passive contact connects its signal to DE9 pin 8 when pressed;
an unplugged joystick reads neutral. GPIO20 remains untouched for future
fire 2. No DE9 pin supplies 5 V or 3.3 V in this version.

This connection supports passive switch joysticks only. Powered autofire,
independent second fire, paddles, mice and other controller protocols are
outside this version. Any later powered interface must keep 5 V away from
the Pi GPIO inputs.

The physical joystick is merged with the existing SORD M5 keypad/left-Alt
joystick controls. MSX1 sees it as joystick 1 through PSG registers 14/15;
joystick 2 is disconnected. The HAT connector remains Atari/C64 wired even
while emulating MSX; do not substitute an MSX controller pinout. Ondra and
PMD 85 retain their keyboard controls; joystick-to-key mappings are deferred.

Add `joysticktest=1` to the single line in the card's `cmdline.txt` for an
on-screen contact diagnostic, then press Enter to continue. Check neutral,
each direction, diagonals, fire and direction-plus-fire with both display
outputs. Firmware builds and host input tests are checked; physical joystick
operation still needs confirmation on Pi 3B+.

### Mono speaker

GPIO12 provides one PWM audio signal to a low-pass filter and amplifier.
Do not drive a speaker directly from the GPIO. The HAT requires only one
audio channel; GPIO13 stays spare. Select the amplifier supply and current
budget to suit the speaker and the Pi power supply.

Current raspiM8 audio uses the onboard 3.5 mm jack. Routing audio to GPIO12
still needs software integration; it is not enabled merely by adding the HAT.

### Video selector

GPIO24 low selects HDMI, high selects RGB222 VGA. Use an
external 10 kOhm pull-down to ground and a switch/jumper to 3.3 V for VGA.
Keep this pin an input and ensure its level is stable before boot.

Selection happens at startup/reboot, not live switching. Firmware GPIO
conditions select the display configuration and matching kernel from one SD
card. Build it with `pio run -t raspi_selector_sdcard` or
`make -C ports/raspi -j8 sdcard-selector`, then copy all files from
`ports/raspi/sdcard-selector-out/` to the boot partition. Both modes are
hardware verified on Pi 3B+: GPIO24 connected to GND selects HDMI, and
connected to 3.3 V selects RGB222 VGA.
See the [selector instructions](../ports/raspi/README.md#boot-time-hdmivga-selector)
for installation and the two-position boot test.

### I2C expansion

GPIO4/5 would carry software I2C, not the Pi 3B+'s normal hardware I2C1 bus.
Expose SDA, SCL, 3.3 V and GND on the expansion connector. Use pull-ups to
3.3 V, accounting for any pull-ups already fitted to expansion boards.

GPIO17 may be exposed as an optional interrupt input. Multiple open-drain
expander interrupt outputs may share it with a suitable pull-up to 3.3 V.
Software I2C and expander interrupt handling still need implementation.

### Reserved pins and safety

- Keep GPIO14/15 available for the 115200-baud serial debug console.
- GPIO0/1 are for a HAT identification EEPROM, not the general expansion bus.
  If an EEPROM is fitted, follow the HAT specification for wiring and pull-ups.
- All GPIO signal connections are 3.3 V. Supply pins marked 5 V are not GPIOs;
  never connect them directly to VGA colour/sync, joystick, selector or I2C lines.
- Provide local supply decoupling and a common ground. Budget amplifier and
  expansion-board current; do not back-power the Pi from an external supply
  without an appropriate power-path design.
- Power off before connecting or changing wiring.

## References

- [Pi 3B+ reduced schematic and J8 header](https://datasheets.raspberrypi.com/rpi3/raspberry-pi-3-b-plus-reduced-schematics.pdf).
- [Raspberry Pi GPIO documentation](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#gpio-and-the-40-pin-header).
- [HAT design guidance](https://github.com/raspberrypi/hats/blob/master/designguide.md).
- [GPIO-based boot configuration selection](https://www.raspberrypi.com/documentation/computers/config_txt.html#the-gpio-filter).
- Current VGA configuration: [config-vga222.txt](../ports/raspi/sdcard/config-vga222.txt).
- [VGA build and test instructions](../ports/raspi/README.md#rgb222-vga-on-pi-3b).
- [Atari joystick schematic, field service manual section 7](https://www.atarimania.com/2600/files/vcs_domestic_field_service_manual.pdf).
- [MSX Technical Data Book, PSG bit assignments section 1.7.12](https://map.grauw.nl/resources/system/msxtech.pdf).
