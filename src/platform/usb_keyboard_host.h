// Volitelny backend klavesnice: TinyUSB HID host nebo PS/2 receiver.
#ifndef USB_KEYBOARD_HOST_H
#define USB_KEYBOARD_HOST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void usb_keyboard_host_init(void);
void usb_keyboard_host_task(void);

enum {
    USB_KEYBOARD_PROBE_WAITING,
    USB_KEYBOARD_PROBE_CHECKING,
    USB_KEYBOARD_PROBE_TIMEOUT,
    USB_KEYBOARD_PROBE_FAILED,
    USB_KEYBOARD_PROBE_READY
};

typedef struct {
    uint32_t task_count;
    uint32_t mount_count;
    uint32_t umount_count;
    uint32_t report_count;
    uint32_t receive_fail_count;
    uint32_t receive_timeout_count;
    uint32_t abort_fail_count;
    uint32_t control_timeout_count;
    uint32_t pio_wait_timeout_count;
    uint32_t last_report_ms;
    uint32_t pending_age_ms;
    uint32_t frame_count;
    uint16_t last_report_len;
    uint16_t tuh_driver;
    uint8_t pio_frame_phase;
    uint8_t pio_bus_phase;
    uint8_t pio_root_idx;
    uint8_t pio_ep_idx;
    uint8_t pio_ep_num;
    uint8_t pio_last_pc;
    uint8_t host_started;
    uint8_t hid_mounted;
    uint8_t receive_pending;
    uint8_t dp_state;
    uint8_t dm_state;
    uint8_t task_phase;
    uint8_t tuh_phase;
    uint8_t tuh_event;
    uint8_t tuh_dev_addr;
    uint8_t tuh_ep_addr;
    uint8_t tuh_enum_state;
    uint8_t dev_addr;
    uint8_t instance;
    uint8_t auto_detect;
    uint8_t backend;             // 0 = native USB, 1 = GPIO PIO-USB
    uint8_t port_connected;
    uint8_t probe_result[2];
    uint32_t probe_attempt;
    uint32_t probe_remaining_ms;
} usb_keyboard_host_status_t;

void usb_keyboard_host_get_status(usb_keyboard_host_status_t *status);

#ifdef __cplusplus
}
#endif

#endif
