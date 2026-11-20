#include "hardware/gpio.h"
#include "usb_keyboard_host.h"
#include "usb_keyboard_input.h"
#include "hid_keys.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const uint columns[] = {20, 21, 22, 26, 27, 28};
static const uint rows[] = {15, 17, 14, 16, 18, 19};
static bool contacts[6][6], outputs[30], levels[30], pullups[30];
static uint64_t clock_us;
static unsigned row_reads;

void gpio_init(uint pin) {
    int allowed = pin == 25;
    for (unsigned i = 0; i < 6; ++i) allowed |= pin == columns[i] || pin == rows[i];
    assert(allowed);
}
void gpio_put(uint pin, bool value) { assert(pin < 30); levels[pin] = value; }
void gpio_set_dir(uint pin, bool output) { assert(pin < 30); outputs[pin] = output; }
void gpio_disable_pulls(uint pin) { assert(pin < 30); pullups[pin] = false; }
void gpio_pull_up(uint pin) { assert(pin < 30); pullups[pin] = true; }
bool gpio_get(uint pin) {
    unsigned row = 0;
    while (row < 6 && rows[row] != pin) ++row;
    assert(row < 6 && !outputs[pin] && pullups[pin]);
    ++row_reads;
    for (unsigned col = 0; col < 6; ++col)
        if (outputs[columns[col]] && !levels[columns[col]] && contacts[row][col]) return false;
    return true;
}
uint32_t time_us_32(void) { return (uint32_t)clock_us; }
absolute_time_t get_absolute_time(void) { return clock_us; }
uint32_t to_ms_since_boot(absolute_time_t value) { return (uint32_t)(value / 1000); }
void busy_wait_us_32(uint32_t delay) { clock_us += delay; }

static void scan(void) {
    clock_us += 2500;
    usb_keyboard_host_task();
    for (unsigned col = 0; col < 6; ++col) assert(!outputs[columns[col]]);
}
static void settle(void) { scan(); scan(); }
static void report(uint8_t key, uint8_t modifiers) {
    uint8_t actual_mod, keys[6];
    usb_keyboard_input_get_report(&actual_mod, keys);
    assert(actual_mod == modifiers && keys[0] == key);
    for (unsigned i = 1; i < 6; ++i) assert(!keys[i]);
}
static void release_all(void) { memset(contacts, 0, sizeof contacts); settle(); report(0, 0); }
static void toggle_function_layer(void) {
    contacts[5][5] = true; settle();
    clock_us += 650000;
    contacts[5][5] = false; settle();
}

int main(void) {
    usb_keyboard_input_init(); usb_keyboard_host_init();
    report(0, 0); assert(!levels[25]);
    usb_keyboard_host_status_t status;
    memset(&status, 0xaa, sizeof status); usb_keyboard_host_get_status(&status);
    for (unsigned i = 0; i < sizeof status; ++i) assert(!((uint8_t *)&status)[i]);

    contacts[4][0] = true; /* A, with two-scan debounce. */
    scan(); report(0, 0); scan(); report(4, 0);
    unsigned reads = row_reads;
    usb_keyboard_host_task(); assert(row_reads == reads); /* Polling respects scan period. */
    contacts[4][0] = false; scan(); report(4, 0);
    contacts[4][0] = true; scan(); report(4, 0); /* Contact bounce. */
    release_all();

    contacts[4][5] = contacts[4][0] = true; settle(); report(4, HID_MOD_LSHIFT);
    release_all();
    contacts[5][5] = true; settle(); /* Held ALT = number/symbol layer. */
    contacts[5][0] = true; settle(); report(0x1e, 0); /* Q -> 1. */
    release_all(); assert(!levels[25]);

    toggle_function_layer(); assert(levels[25]);
    contacts[5][0] = true; settle(); report(0x3a, 0); /* Q -> F1. */
    contacts[4][5] = true; settle(); report(0x3a, HID_MOD_LCTRL);
    release_all();
    /* F-layer T/Y/U/I expose SAPI-1's ANK-1 buttons on Bobricius hardware. */
    static const unsigned button_rows[] = {5, 3, 3, 3};
    static const unsigned button_cols[] = {4, 4, 3, 2};
    static const uint8_t button_keys[] = {HID_F5, HID_F6, HID_F7, HID_F8};
    for (unsigned i = 0; i < 4; ++i) {
        contacts[button_rows[i]][button_cols[i]] = true;
        settle(); report(button_keys[i], 0); release_all();
    }
    contacts[2][2] = true; settle(); report(HID_SCROLL_LOCK, 0); /* M opens menu. */
    assert(usb_keyboard_input_hotkey_held(HID_SCROLL_LOCK));
    uint8_t modifiers, keys[6];
    usb_keyboard_input_get_machine_report(&modifiers, keys);
    assert(!modifiers && !keys[0]);
    release_all();
    toggle_function_layer(); assert(!levels[25]);
    contacts[4][0] = true; settle(); report(4, 0); release_all();

    clock_us = UINT32_MAX - 1000u;
    usb_keyboard_host_init();
    contacts[4][0] = true; settle(); report(4, 0); release_all();
    puts("Bobricius matrix: GPIO scanning, debounce, Shift/FN/F layers, menu and timer wrap passed");
    return 0;
}
