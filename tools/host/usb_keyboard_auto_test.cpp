// Exercise the real detection loop, HCD dispatcher and status renderer with
// mocked USB devices and time. Physical enumeration/timing still need a Pico.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include "usb_test_hal.h"
#include "usb_keyboard_host.h"
#include "usb_keyboard_detect_screen.h"
#include "fb_draw.h"

static uint64_t test_ms;
static int active_port = -1;
static bool stack_inited, mounted, present[2], fail_port[2];
static uint32_t test_clock = 240000000;
static unsigned starts[2], stops[2], calls[2], aborts, clears, reports;
static unsigned gpio_reads;
static std::string screen;

extern "C" {
volatile uint32_t picondra_tuh_control_timeout_count;
volatile uint16_t picondra_tuh_driver;
volatile uint8_t picondra_tuh_phase, picondra_tuh_event, picondra_tuh_dev_addr;
volatile uint8_t picondra_tuh_ep_addr, picondra_tuh_enum_state;
volatile uint8_t picondra_pio_frame_phase, picondra_pio_bus_phase;
volatile uint8_t picondra_pio_root_idx, picondra_pio_ep_idx, picondra_pio_ep_num;
volatile uint8_t picondra_pio_last_pc;
volatile uint32_t picondra_pio_wait_timeout_count;

uint64_t time_us_64(void) { return test_ms * 1000; }
uint32_t clock_get_hz(int) { return test_clock; }
bool gpio_get(unsigned pin) { assert(pin == 14 || pin == 15); ++gpio_reads; return false; }
uint32_t pio_usb_host_get_frame_number(void) { assert(active_port == 1); return 123; }

static void called(uint8_t port, unsigned expected) {
    assert(port == expected && active_port == (int)port);
    ++calls[port];
}
#define BACKEND(prefix, port) \
bool prefix##hcd_init(uint8_t p, const tusb_rhport_init_t *) { \
    assert(p == port && active_port == -1); ++starts[p]; \
    if (fail_port[p]) return false; active_port = p; return true; } \
bool prefix##hcd_deinit(uint8_t p) { called(p, port); ++stops[p]; active_port = -1; return true; } \
void prefix##hcd_port_reset(uint8_t p) { called(p, port); } \
void prefix##hcd_port_reset_end(uint8_t p) { called(p, port); } \
bool prefix##hcd_port_connect_status(uint8_t p) { called(p, port); return present[p]; } \
tusb_speed_t prefix##hcd_port_speed_get(uint8_t p) { called(p, port); return TUSB_SPEED_FULL; } \
void prefix##hcd_device_close(uint8_t p, uint8_t) { called(p, port); } \
uint32_t prefix##hcd_frame_number(uint8_t p) { called(p, port); return 100 + p; } \
void prefix##hcd_int_enable(uint8_t p) { called(p, port); } \
void prefix##hcd_int_disable(uint8_t p) { called(p, port); } \
bool prefix##hcd_edpt_open(uint8_t p, uint8_t, const tusb_desc_endpoint_t *) { called(p, port); return true; } \
bool prefix##hcd_edpt_xfer(uint8_t p, uint8_t, uint8_t, uint8_t *, uint16_t) { called(p, port); return true; } \
bool prefix##hcd_edpt_abort_xfer(uint8_t p, uint8_t, uint8_t) { called(p, port); return true; } \
bool prefix##hcd_setup_send(uint8_t p, uint8_t, const uint8_t *) { called(p, port); return true; } \
bool prefix##hcd_edpt_clear_stall(uint8_t p, uint8_t, uint8_t) { called(p, port); return true; }
BACKEND(picom8_native_, 0)
BACKEND(picom8_pio_, 1)

bool picom8_pio_hcd_configure(uint8_t port, uint32_t id, const void *config) {
    assert(port == 1 && id == TUH_CFGID_RPI_PIO_USB_CONFIGURATION);
    const pio_usb_configuration_t *c = (const pio_usb_configuration_t *)config;
    assert(c->pin_dp == 14 && c->tx_ch == 1);
    assert(c->pio_tx_num == 1 && c->pio_rx_num == 1);
    assert(c->sm_tx == 0 && c->sm_rx == 1 && c->sm_eop == 2);
    return true;
}
bool tuh_configure(uint8_t p, uint32_t id, const void *c) { return hcd_configure(p, id, c); }
bool tusb_init(uint8_t p, const tusb_rhport_init_t *c) {
    assert(!stack_inited && c->role == TUSB_ROLE_HOST);
    stack_inited = true;
    return hcd_init(p, c);
}
bool tuh_inited(void) { return stack_inited; }
bool tuh_deinit(uint8_t p) {
    assert(stack_inited);
    hcd_int_disable(p);
    assert(hcd_deinit(p));
    // Match the real stack: endpoint and HID cleanup follow hardware deinit.
    unsigned before = calls[p];
    hcd_device_close(p, 1);
    assert(!hcd_edpt_abort_xfer(p, 1, 0x81) && calls[p] == before);
    if (mounted) tuh_hid_umount_cb(1, 0);
    mounted = false;
    stack_inited = false;
    return true;
}
void tuh_task_ext(uint32_t, bool) {
    if (present[active_port] && !mounted) {
        mounted = true;
        tuh_hid_mount_cb(1, 0, NULL, 0);
    }
}
bool tuh_hid_mounted(uint8_t, uint8_t) { return mounted; }
bool tuh_hid_receive_ready(uint8_t, uint8_t) { return mounted; }
bool tuh_hid_receive_report(uint8_t, uint8_t) { return mounted; }
bool tuh_hid_receive_abort(uint8_t, uint8_t) {
    assert(active_port == 1); ++aborts; return true;
}
uint8_t tuh_hid_interface_protocol(uint8_t, uint8_t instance) {
    return instance == 0 ? HID_ITF_PROTOCOL_KEYBOARD : 2;
}
void usb_keyboard_input_clear_report(void) { ++clears; }
void usb_keyboard_input_set_report(uint8_t modifiers, const uint8_t *keys) {
    assert(modifiers == 2 && keys[0] == 4); ++reports;
}
void fb_draw_begin(void) { screen.clear(); }
void fb_fill_rect(int x, int y, int w, int h, uint8_t) {
    assert(x == 0 && y == 0 && w == VGA_FB_W && h == VGA_FB_H);
}
void fb_draw_text(int x, int y, const char *s, uint8_t, uint8_t, int scale, int) {
    assert(x >= 0 && y >= 0 && x + strlen(s) * 6 * scale <= VGA_FB_W);
    assert(y + 8 * scale <= VGA_FB_H);
    screen += s; screen += '\n';
}
}

static usb_keyboard_host_status_t status(void) {
    usb_keyboard_host_status_t s = {};
    usb_keyboard_host_get_status(&s);
    usb_keyboard_detect_draw(&s);
    return s;
}
static void tick(uint32_t ms) { test_ms += ms; usb_keyboard_host_task(); }
static void unplug(void) {
    present[active_port] = false;
    mounted = false;
    tuh_hid_umount_cb(1, 0);
    usb_keyboard_host_task();
}
static void exercise_dispatch(uint8_t port) {
    tusb_desc_endpoint_t ep = {};
    uint8_t bytes[8] = {};
    hcd_int_enable(port);
    hcd_port_reset(port);
    hcd_port_reset_end(port);
    assert(hcd_port_speed_get(port) == TUSB_SPEED_FULL);
    assert(hcd_frame_number(port) == 100u + port);
    assert(hcd_edpt_open(port, 1, &ep));
    assert(hcd_edpt_xfer(port, 1, 0x81, bytes, 8));
    assert(hcd_edpt_abort_xfer(port, 1, 0x81));
    assert(hcd_setup_send(port, 1, bytes));
    assert(hcd_edpt_clear_stall(port, 1, 0x81));
    hcd_device_close(port, 1);
    assert(!hcd_init(port ^ 1, NULL));
    assert(!hcd_edpt_xfer(7, 1, 0x81, bytes, 8));
}

int main(void) {
    usb_keyboard_host_init();
    assert(active_port == 0 && starts[0] == 1);
    assert(status().auto_detect && status().probe_remaining_ms == 4000);
    assert(!gpio_reads); // Native detection does not read the GPIO USB pins.
    exercise_dispatch(0);
    tuh_hid_mount_cb(1, 1, NULL, 0); // A mouse cannot select the port.
    assert(!status().hid_mounted);
    tick(3999);
    assert(active_port == 0 && status().probe_remaining_ms == 1);
    tick(1);
    assert(active_port == 1 && stops[0] == 1);
    assert(status().probe_result[0] == USB_KEYBOARD_PROBE_TIMEOUT);
    assert(screen.find("no keyboard / timeout") != std::string::npos);
    exercise_dispatch(1);
    present[1] = true;
    tick(0);
    assert(status().hid_mounted && status().backend == 1);
    assert(screen.find("Selected: GPIO USB keyboard") != std::string::npos);
    const uint8_t report[8] = {2, 0, 4};
    tuh_hid_report_received_cb(1, 0, report, sizeof(report));
    assert(reports == 1);
    tuh_hid_report_received_cb(1, 1, report, sizeof(report));
    tuh_hid_umount_cb(1, 1); // Another interface must not clear a keyboard.
    assert(status().hid_mounted && reports == 1);
    tick(5000);
    assert(active_port == 1 && aborts > 0); // A quiet keyboard stays selected.
    unplug();
    assert(active_port == 0 && !status().hid_mounted && clears > 0);

    // Repeated no-device cycles must always close the previous controller.
    for (unsigned i = 0; i < 100; ++i) tick(4000);
    assert(active_port == 0 && starts[0] == stops[0] + 1);
    assert(starts[1] == stops[1]);
    present[0] = present[1] = true;
    tick(0);
    assert(status().hid_mounted && status().backend == 0); // Native priority.
    assert(screen.find("Selected: native USB keyboard") != std::string::npos);
    tick(20000);
    assert(active_port == 0);
    unplug();
    tick(0);
    assert(status().hid_mounted && status().backend == 1); // Move to GPIO.

    // Failed init must release TinyUSB state and allow the next backend.
    fail_port[0] = true;
    unplug();
    assert(active_port == -1 && !stack_inited);
    assert(status().probe_result[0] == USB_KEYBOARD_PROBE_FAILED);
    assert(screen.find("host init failed") != std::string::npos);
    tick(4000);
    assert(active_port == 1);
    fail_port[0] = false;

    // Deadlines use a wrapping millisecond clock, including long uptime.
    test_ms = UINT32_MAX - 10u;
    tick(4000); // Start native; no keyboard present.
    assert(active_port == 0);
    tick(3999);
    assert(active_port == 0);
    tick(1);
    assert(active_port == 1);

    // Invalid PIO clock leaves native USB usable on the following attempt.
    tick(4000);
    assert(active_port == 0);
    test_clock = 250000000;
    tick(4000);
    assert(active_port == -1 && status().probe_result[1] == USB_KEYBOARD_PROBE_FAILED);
    tick(4000);
    assert(active_port == 0);
    puts("USB autodetection: selection, retries, hotplug, failures, wrap, HCD dispatch and screen passed");
}
