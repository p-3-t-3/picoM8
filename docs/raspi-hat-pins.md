# Raspberry Pi 3B+ HAT pin assignments

This document describes the RGB222 VGA, six-input joystick, mono speaker,
HDMI/VGA selector and I2C expansion connections for the proposed raspiM8 HAT.

**GPIO numbers are BCM numbers. Header pins are physical positions on the
Pi's 40-pin J8 connector. They are not interchangeable:** GPIO12 is header
pin 32; header pin 12 is GPIO18.

## Assignment status

- **Tested:** RGB222 VGA with separate H/V sync; confirmed on Pi 3B+ with
  the diagnostic pattern and all four emulators.
- **Tested:** GPIO24 boot-time HDMI/VGA selection with both kernels on one
  SD card; GND selects HDMI and 3.3 V selects RGB222 VGA on Pi 3B+.
- **Planned:** proposed HAT assignments for joystick, speaker and
  software I2C. These are not yet implemented or confirmed on a HAT PCB.
- **Optional:** an expansion interrupt input, not required for the first board.
- **Reserved:** serial debugging and HAT identification; do not allocate
  these pins to other HAT functions.
- **Spare:** no assignment in this proposal.

VGA assignments must stay unchanged to match the tested wiring. Joystick
signal-to-GPIO assignments below are a concrete proposal, not a finalized
connector or PCB pinout.

## Quick list by function

| Function | BCM GPIO(s) | Physical header pin(s) | Status / order |
| --- | --- | --- | --- |
| VGA blue | GPIO10 + GPIO11 | 19 + 23 | Tested; weaker + stronger bit |
| VGA green | GPIO18 + GPIO19 | 12 + 35 | Tested; weaker + stronger bit |
| VGA red | GPIO26 + GPIO27 | 37 + 13 | Tested; weaker + stronger bit |
| VGA horizontal sync | GPIO3 | 5 | Tested; separate H sync |
| VGA vertical sync | GPIO2 | 3 | Tested; separate V sync |
| Joystick up | GPIO6 | 31 | Planned input |
| Joystick down | GPIO7 | 26 | Planned input |
| Joystick left | GPIO8 | 24 | Planned input |
| Joystick right | GPIO9 | 21 | Planned input |
| Joystick fire 1 | GPIO16 | 36 | Planned input |
| Joystick fire 2 | GPIO20 | 38 | Planned input |
| Mono speaker audio | GPIO12 | 32 | Planned PWM output to filter/amplifier |
| HDMI/VGA selector | GPIO24 | 18 | Tested boot-time input; low = HDMI, high = VGA |
| Expansion I2C SDA | GPIO4 | 7 | Planned software I2C |
| Expansion I2C SCL | GPIO5 | 29 | Planned software I2C |
| Expansion interrupt | GPIO17 | 11 | Optional input |
| Serial TX + RX | GPIO14 + GPIO15 | 8 + 10 | Reserved; Pi TX + Pi RX |
| HAT ID SDA + SCL | GPIO0 + GPIO1 | 27 + 28 | Reserved for identification EEPROM |
| Unassigned GPIOs | GPIO13, GPIO21, GPIO22, GPIO23, GPIO25 | 33, 40, 15, 16, 22 | Spare |

The five core HAT functions use **18 GPIOs**. Serial debugging and HAT ID
reserve another four. Six GPIOs remain outside the core assignment: five
unassigned pins and GPIO17 provisionally set aside for an optional interrupt.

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
| 21 | GPIO9 | Joystick right | Planned |
| 22 | GPIO25 | Unassigned | Spare |
| 23 | GPIO11 | VGA blue, stronger bit | Tested |
| 24 | GPIO8 | Joystick left | Planned |
| 25 | GND | Common ground | Ground |
| 26 | GPIO7 | Joystick down | Planned |
| 27 | GPIO0 / ID_SD | HAT identification EEPROM SDA | Reserved |
| 28 | GPIO1 / ID_SC | HAT identification EEPROM SCL | Reserved |
| 29 | GPIO5 | Expansion I2C SCL | Planned |
| 30 | GND | Common ground | Ground |
| 31 | GPIO6 | Joystick up | Planned |
| 32 | GPIO12 | Mono PWM audio to filter/amplifier | Planned |
| 33 | GPIO13 | Unassigned; not reserved for a second audio channel | Spare |
| 34 | GND | Common ground | Ground |
| 35 | GPIO19 | VGA green, stronger bit | Tested |
| 36 | GPIO16 | Joystick fire 1 | Planned |
| 37 | GPIO26 | VGA red, weaker bit | Tested |
| 38 | GPIO20 | Joystick fire 2 | Planned |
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

Use six active-low inputs with pull-ups to 3.3 V; a passive joystick contact
connects its signal to ground when pressed. Native GPIO inputs keep the
joystick independent of an I2C expander.

**The DE9 connector pinout is not specified by this document.** Agree the
exact direction, Fire1, Fire2, ground and any power connections before PCB
layout. Check connector front/back orientation. Powered joystick electronics
must not expose the Pi GPIOs to 5 V; add suitable protection or level conversion
where needed.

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
