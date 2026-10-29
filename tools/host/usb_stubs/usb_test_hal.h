#ifndef USB_TEST_HAL_H
#define USB_TEST_HAL_H
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum { TUSB_SPEED_FULL, TUSB_SPEED_INVALID = 0xff } tusb_speed_t;
enum { TUSB_ROLE_HOST = 1, HID_ITF_PROTOCOL_KEYBOARD = 1,
       TUH_CFGID_RPI_PIO_USB_CONFIGURATION = 1, clk_sys = 0 };
typedef struct { uint8_t role; tusb_speed_t speed; } tusb_rhport_init_t;
typedef struct { uint8_t address; } tusb_desc_endpoint_t;
typedef struct {
    uint8_t pin_dp, pio_tx_num, pio_rx_num, sm_tx, sm_rx, sm_eop, tx_ch;
    bool skip_alarm_pool;
} pio_usb_configuration_t;
#define PIO_USB_DEFAULT_CONFIG {}
uint64_t time_us_64(void);
uint32_t clock_get_hz(int);
bool gpio_get(unsigned);
uint32_t pio_usb_host_get_frame_number(void);
bool tusb_init(uint8_t, const tusb_rhport_init_t *);
bool tuh_configure(uint8_t, uint32_t, const void *);
bool tuh_inited(void);
bool tuh_deinit(uint8_t);
void tuh_task_ext(uint32_t, bool);
bool tuh_hid_mounted(uint8_t, uint8_t);
bool tuh_hid_receive_ready(uint8_t, uint8_t);
bool tuh_hid_receive_report(uint8_t, uint8_t);
bool tuh_hid_receive_abort(uint8_t, uint8_t);
uint8_t tuh_hid_interface_protocol(uint8_t, uint8_t);
void tuh_hid_mount_cb(uint8_t, uint8_t, const uint8_t *, uint16_t);
void tuh_hid_umount_cb(uint8_t, uint8_t);
void tuh_hid_report_received_cb(uint8_t, uint8_t, const uint8_t *, uint16_t);
bool hcd_configure(uint8_t, uint32_t, const void *);
bool hcd_init(uint8_t, const tusb_rhport_init_t *);
bool hcd_deinit(uint8_t);
bool hcd_port_connect_status(uint8_t);
void hcd_port_reset(uint8_t);
void hcd_port_reset_end(uint8_t);
tusb_speed_t hcd_port_speed_get(uint8_t);
void hcd_device_close(uint8_t, uint8_t);
uint32_t hcd_frame_number(uint8_t);
void hcd_int_enable(uint8_t);
void hcd_int_disable(uint8_t);
bool hcd_edpt_open(uint8_t, uint8_t, const tusb_desc_endpoint_t *);
bool hcd_edpt_xfer(uint8_t, uint8_t, uint8_t, uint8_t *, uint16_t);
bool hcd_edpt_abort_xfer(uint8_t, uint8_t, uint8_t);
bool hcd_setup_send(uint8_t, uint8_t, const uint8_t *);
bool hcd_edpt_clear_stall(uint8_t, uint8_t, uint8_t);
#ifdef __cplusplus
}
#endif
#endif
