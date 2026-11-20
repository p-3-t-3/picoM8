#include "usb_keyboard_host.h"

#include <string.h>

#if PICOM8_KEYBOARD_MATRIX
#include "matrix_keyboard.h"

extern "C" void usb_keyboard_host_init(void) { matrix_keyboard_init(); }
extern "C" void usb_keyboard_host_task(void) { matrix_keyboard_task(); }
extern "C" void usb_keyboard_host_get_status(usb_keyboard_host_status_t *status) {
    if (status) memset(status, 0, sizeof *status);
}

#else
#include <Arduino.h>
#include "pico/time.h"
#include "tusb.h"
#include "host/hcd.h"

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "pio_usb.h"

extern "C" {
#include "usb_keyboard_input.h"
}

extern "C" volatile uint32_t picondra_tuh_control_timeout_count;
extern "C" volatile uint16_t picondra_tuh_driver;
extern "C" volatile uint8_t picondra_tuh_phase;
extern "C" volatile uint8_t picondra_tuh_event;
extern "C" volatile uint8_t picondra_tuh_dev_addr;
extern "C" volatile uint8_t picondra_tuh_ep_addr;
extern "C" volatile uint8_t picondra_tuh_enum_state;
extern "C" volatile uint8_t picondra_pio_frame_phase;
extern "C" volatile uint8_t picondra_pio_bus_phase;
extern "C" volatile uint8_t picondra_pio_root_idx;
extern "C" volatile uint8_t picondra_pio_ep_idx;
extern "C" volatile uint8_t picondra_pio_ep_num;
extern "C" volatile uint8_t picondra_pio_last_pc;
extern "C" volatile uint32_t picondra_pio_wait_timeout_count;

#ifndef PICOM8_USB_DP_PIN
#define PICOM8_USB_DP_PIN 14
#endif

#ifndef PICOM8_PIO_USB_DMA_CH
#define PICOM8_PIO_USB_DMA_CH 1
#endif

#ifndef PICOM8_USB_HID_ABORT_MS
#define PICOM8_USB_HID_ABORT_MS 100u
#endif

#ifndef PICOM8_USB_PROBE_MS
#define PICOM8_USB_PROBE_MS 4000u
#endif

static uint8_t keyboard_rhport;
static uint32_t probe_started_ms;
static bool host_started;
static volatile usb_keyboard_host_status_t host_status;
static uint8_t keyboard_dev_addr;
static uint8_t keyboard_instance;
static bool keyboard_mounted;
static bool keyboard_receive_pending;
static uint32_t keyboard_receive_start_ms;

static uint32_t now_ms32(void) {
    return (uint32_t)(time_us_64() / 1000u);
}

static uint32_t host_frame_number(void) {
    return host_started && keyboard_rhport == 1 ? pio_usb_host_get_frame_number() : 0;
}

static void update_host_debug_state(void) {
    host_status.frame_count = host_frame_number();
    host_status.receive_pending = keyboard_receive_pending ? 1u : 0u;
    host_status.pending_age_ms = keyboard_receive_pending
            ? (now_ms32() - keyboard_receive_start_ms)
            : 0u;
    host_status.dp_state = keyboard_rhport == 1 && gpio_get(PICOM8_USB_DP_PIN);
    host_status.dm_state = keyboard_rhport == 1 && gpio_get(PICOM8_USB_DP_PIN + 1u);
}

static bool start_keyboard_receive(void) {
    if (!keyboard_mounted) return false;
    if (!tuh_hid_mounted(keyboard_dev_addr, keyboard_instance)) return false;
    if (!tuh_hid_receive_ready(keyboard_dev_addr, keyboard_instance))
        return false;

    bool ok = tuh_hid_receive_report(keyboard_dev_addr, keyboard_instance);
    keyboard_receive_pending = ok;
    if (ok) {
        keyboard_receive_start_ms = now_ms32();
    } else {
        ++host_status.receive_fail_count;
    }
    update_host_debug_state();
    return ok;
}

static void check_keyboard_receive(void) {
    if (!keyboard_receive_pending) return;

    update_host_debug_state();
#if PICOM8_USB_HID_ABORT_MS > 0
    // The RP2040 native HCD cannot abort endpoint transfers. The existing
    // watchdog is for PIO-USB; a quiet native keyboard can wait normally.
    if (keyboard_rhport == 0) return;
    if (host_status.pending_age_ms < PICOM8_USB_HID_ABORT_MS) return;

    ++host_status.receive_timeout_count;
    if (tuh_hid_receive_abort(keyboard_dev_addr, keyboard_instance)) {
        keyboard_receive_pending = false;
        update_host_debug_state();
        start_keyboard_receive();
    } else {
        ++host_status.abort_fail_count;
    }
#endif
}

static bool start_host(void) {
    if (keyboard_rhport == 1) {
        if (clock_get_hz(clk_sys) % 12000000u) return false;

        pio_usb_configuration_t pio_cfg = PIO_USB_DEFAULT_CONFIG;
        pio_cfg.pin_dp = PICOM8_USB_DP_PIN;
        pio_cfg.pio_tx_num = 1;
        pio_cfg.pio_rx_num = 1;
        pio_cfg.sm_tx = 0;
        pio_cfg.sm_rx = 1;
        pio_cfg.sm_eop = 2;
        pio_cfg.tx_ch = PICOM8_PIO_USB_DMA_CH;
        if (!tuh_configure(keyboard_rhport,
                           TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &pio_cfg))
            return false;
    }

    tusb_rhport_init_t rh_init = {};
    rh_init.role = TUSB_ROLE_HOST;
    rh_init.speed = TUSB_SPEED_FULL;
    return tusb_init(keyboard_rhport, &rh_init);
}

static void start_probe(void) {
    host_status.backend = keyboard_rhport;
    host_started = start_host();
    if (!host_started && tuh_inited()) tuh_deinit(keyboard_rhport);
    host_status.host_started = host_started ? 1u : 0u;
    probe_started_ms = now_ms32();
    ++host_status.probe_attempt;
    host_status.probe_result[keyboard_rhport] = host_started
        ? USB_KEYBOARD_PROBE_CHECKING : USB_KEYBOARD_PROBE_FAILED;
}

extern "C" void usb_keyboard_host_init(void) {
    keyboard_rhport = 0;
    start_probe();
}

static void check_probe(void) {
    if (keyboard_mounted) return;
    if (now_ms32() - probe_started_ms < PICOM8_USB_PROBE_MS) return;
    if (host_started) {
        host_status.probe_result[keyboard_rhport] = USB_KEYBOARD_PROBE_TIMEOUT;
        // Stop IRQs and release the old HCD before TinyUSB creates its next
        // queue and class-driver state. Never switch inside a HID callback.
        tuh_deinit(keyboard_rhport);
        host_started = false;
    }
    keyboard_receive_pending = false;
    usb_keyboard_input_clear_report();
    keyboard_rhport ^= 1u;
    start_probe();
}

extern "C" void usb_keyboard_host_task(void) {
    if (host_started) {
        host_status.task_phase = 1;
        ++host_status.task_count;
        host_status.task_phase = 3;
        tuh_task_ext(0, false);
        host_status.task_phase = 4;
        if (keyboard_receive_pending)
            check_keyboard_receive();
        else
            start_keyboard_receive();
        host_status.task_phase = 0;
    }
    check_probe();
}

extern "C" void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance,
                                  uint8_t const *desc_report,
                                  uint16_t desc_len) {
    (void)desc_report;
    (void)desc_len;

    if (tuh_hid_interface_protocol(dev_addr, instance) == HID_ITF_PROTOCOL_KEYBOARD) {
        keyboard_dev_addr = dev_addr;
        keyboard_instance = instance;
        keyboard_mounted = true;
        keyboard_receive_pending = false;
        host_status.hid_mounted = 1;
        host_status.dev_addr = dev_addr;
        host_status.instance = instance;
        ++host_status.mount_count;
        host_status.probe_result[keyboard_rhport] = USB_KEYBOARD_PROBE_READY;
        update_host_debug_state();
        start_keyboard_receive();
    }
}

extern "C" void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance) {
    if (!keyboard_mounted || dev_addr != keyboard_dev_addr ||
        instance != keyboard_instance) return;
    keyboard_mounted = false;
    keyboard_receive_pending = false;
    host_status.hid_mounted = 0;
    ++host_status.umount_count;
    update_host_debug_state();
    usb_keyboard_input_clear_report();
    // Resume searching on unplug, including a keyboard moved to the other port.
    probe_started_ms = now_ms32() - PICOM8_USB_PROBE_MS;
}

extern "C" void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance,
                                            uint8_t const *report,
                                            uint16_t len) {
    if (!keyboard_mounted || dev_addr != keyboard_dev_addr ||
        instance != keyboard_instance) return;
    keyboard_receive_pending = false;
    if (tuh_hid_interface_protocol(dev_addr, instance) == HID_ITF_PROTOCOL_KEYBOARD) {
        ++host_status.report_count;
        host_status.last_report_ms = now_ms32();
        host_status.last_report_len = len;
        update_host_debug_state();
        if (len >= 8) {
            const uint8_t *keycodes = report + 2;
            usb_keyboard_input_set_report(report[0], keycodes);
        }
        start_keyboard_receive();
    }
}

extern "C" void usb_keyboard_host_get_status(
        usb_keyboard_host_status_t *status) {
    if (!status) return;
    status->task_count = host_status.task_count;
    status->mount_count = host_status.mount_count;
    status->umount_count = host_status.umount_count;
    status->report_count = host_status.report_count;
    status->receive_fail_count = host_status.receive_fail_count;
    status->receive_timeout_count = host_status.receive_timeout_count;
    status->abort_fail_count = host_status.abort_fail_count;
    status->control_timeout_count = picondra_tuh_control_timeout_count;
    status->pio_wait_timeout_count = picondra_pio_wait_timeout_count;
    status->last_report_ms = host_status.last_report_ms;
    status->pending_age_ms = host_status.pending_age_ms;
    status->frame_count = host_frame_number();
    status->last_report_len = host_status.last_report_len;
    status->tuh_driver = picondra_tuh_driver;
    status->pio_frame_phase = picondra_pio_frame_phase;
    status->pio_bus_phase = picondra_pio_bus_phase;
    status->pio_root_idx = picondra_pio_root_idx;
    status->pio_ep_idx = picondra_pio_ep_idx;
    status->pio_ep_num = picondra_pio_ep_num;
    status->pio_last_pc = picondra_pio_last_pc;
    status->host_started = host_status.host_started;
    status->hid_mounted = host_status.hid_mounted;
    status->receive_pending = host_status.receive_pending;
    status->dp_state = keyboard_rhport == 1 && gpio_get(PICOM8_USB_DP_PIN);
    status->dm_state = keyboard_rhport == 1 && gpio_get(PICOM8_USB_DP_PIN + 1u);
    status->task_phase = host_status.task_phase;
    status->tuh_phase = picondra_tuh_phase;
    status->tuh_event = picondra_tuh_event;
    status->tuh_dev_addr = picondra_tuh_dev_addr;
    status->tuh_ep_addr = picondra_tuh_ep_addr;
    status->tuh_enum_state = picondra_tuh_enum_state;
    status->dev_addr = host_status.dev_addr;
    status->instance = host_status.instance;
    status->backend = keyboard_rhport;
    status->port_connected = host_started && hcd_port_connect_status(keyboard_rhport);
    status->probe_result[0] = host_status.probe_result[0];
    status->probe_result[1] = host_status.probe_result[1];
    status->probe_attempt = host_status.probe_attempt;
    status->probe_remaining_ms = 0;
    uint32_t elapsed = now_ms32() - probe_started_ms;
    if (!keyboard_mounted && elapsed < PICOM8_USB_PROBE_MS)
        status->probe_remaining_ms = PICOM8_USB_PROBE_MS - elapsed;
}
#endif
