#include "joystick.h"
#include "usb_keyboard_input.h"
#include "hid_keys.h"
#include "../../src/devices/ay8910.h"
#include "../../src/machines/sordm5/sordm5.h"
#include "../../src/machines/msx1/msx1.h"
#include <assert.h>
#include <stdio.h>

static uint8_t physical_state;
uint8_t joystick_read(void) { return physical_state; }

// The real Z80 core exposes the callbacks bound by msx1_bus_init().
extern uint8_t (*io_read)(uint16_t port);
extern void (*io_write)(uint16_t port, uint8_t value);

static void psg_write(uint8_t reg, uint8_t value) {
    io_write(0xa0, reg);
    io_write(0xa1, value);
}

static uint8_t psg_read(uint8_t reg) {
    io_write(0xa0, reg);
    return io_read(0xa2);
}

// M5 port 37h carries directions only: bits 0-3 are joystick 1 right, up,
// left, down (webulator, MAME). Its trigger is wired across key "1".
static uint8_t m5_port(uint8_t state) {
    return (uint8_t)(((state & JOYSTICK_RIGHT) ? 0x01 : 0) |
                     ((state & JOYSTICK_UP)    ? 0x02 : 0) |
                     ((state & JOYSTICK_LEFT)  ? 0x04 : 0) |
                     ((state & JOYSTICK_DOWN)  ? 0x08 : 0));
}

int main(void) {
    usb_keyboard_input_init();
    ay8910_init(AY8910_MSX_CLOCK_HZ, 44100);
    ay8910_write_addr(14);
    assert(ay8910_read_data() == 0xff); // Disconnected input floats high.
    msx1_bus_init();
    psg_write(7, 0xbf); // A input, B output, audio disabled.

    for (unsigned state = 0; state < 32; ++state) {
        physical_state = (uint8_t)state;
        sordm5_keyboard_update();
        assert(sordm5_joystick() == m5_port((uint8_t)state)); // M5 is active high.
        assert(sordm5_keyboard_row(1) == ((state & JOYSTICK_FIRE) ? 0x01 : 0x00));
        psg_write(15, 0x8f); // Port 1, common low, triggers released.
        assert(psg_read(14) == (uint8_t)~state); // MSX is active low.
        psg_write(15, 0xcf); // Port 2 is disconnected.
        assert(psg_read(14) == 0xff);
        psg_write(15, 0x9f); // Port 1 common high inhibits contacts.
        assert(psg_read(14) == 0xff);
        msx1_keyboard_update();
        for (int row = 0; row < MSX1_KEY_ROWS; ++row)
            assert(msx1_keyboard_row(row) == 0xff);
    }

    // Physical and keyboard-emulated M5 controls combine independently.
    const uint8_t keys[6] = { 0x60, 0, 0, 0, 0, 0 }; // Keypad 8.
    usb_keyboard_input_set_report(HID_MOD_LALT, keys);
    physical_state = JOYSTICK_RIGHT;
    sordm5_keyboard_update();
    assert(sordm5_joystick() == m5_port(JOYSTICK_UP | JOYSTICK_RIGHT));
    assert(sordm5_keyboard_row(1) == 0x01); // Left Alt = trigger 1; keypad 8 types no digit.
    usb_keyboard_input_clear_report();
    physical_state = 0;
    sordm5_keyboard_update();
    assert(sordm5_joystick() == 0);

    psg_write(15, 0x8e); // Port 1 trigger A driven low by the guest.
    assert(psg_read(14) == 0xef);
    psg_write(15, 0x8d); // Port 1 trigger B driven low by the guest.
    assert(psg_read(14) == 0xdf);
    psg_write(15, 0xcb); // Port 2 trigger A output also reads back low.
    assert(psg_read(14) == 0xef);

    // Output mode returns port A's latch, independent of physical contacts.
    psg_write(7, 0xff);
    psg_write(14, 0xa5);
    physical_state = JOYSTICK_UP | JOYSTICK_FIRE;
    assert(psg_read(14) == 0xa5);
    psg_write(7, 0xbf);
    psg_write(15, 0x8f);
    assert(psg_read(14) == 0xee);

    for (int cold = 0; cold <= 1; ++cold) {
        msx1_bus_reset(cold);
        assert(psg_read(14) == 0xff); // Reset restores selector/output latches.
        psg_write(7, 0xbf);
        psg_write(15, 0x8f);
        assert(psg_read(14) == 0xee); // Machine wiring is still connected.
    }
    ay8910_set_port_a_reader(NULL);
    assert(psg_read(14) == 0xff);
    puts("PASS: M5 keyboard merge and MSX PSG polarity, port selection, outputs and reset");
    return 0;
}
