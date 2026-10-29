#if defined(PICOM8_KEYBOARD_AUTO_USB) && PICOM8_KEYBOARD_AUTO_USB
#include "tusb.h"
#include "host/hcd.h"

// The upstream controllers expose the same API. Compile each under its own
// prefix and route by physical root port: 0 = native, 1 = PIO.
#define DECLARE_HCD(prefix) \
bool prefix##hcd_init(uint8_t, const tusb_rhport_init_t *); \
bool prefix##hcd_deinit(uint8_t); \
void prefix##hcd_port_reset(uint8_t); \
void prefix##hcd_port_reset_end(uint8_t); \
bool prefix##hcd_port_connect_status(uint8_t); \
tusb_speed_t prefix##hcd_port_speed_get(uint8_t); \
void prefix##hcd_device_close(uint8_t, uint8_t); \
uint32_t prefix##hcd_frame_number(uint8_t); \
void prefix##hcd_int_enable(uint8_t); \
void prefix##hcd_int_disable(uint8_t); \
bool prefix##hcd_edpt_open(uint8_t, uint8_t, const tusb_desc_endpoint_t *); \
bool prefix##hcd_edpt_xfer(uint8_t, uint8_t, uint8_t, uint8_t *, uint16_t); \
bool prefix##hcd_edpt_abort_xfer(uint8_t, uint8_t, uint8_t); \
bool prefix##hcd_setup_send(uint8_t, uint8_t, const uint8_t *); \
bool prefix##hcd_edpt_clear_stall(uint8_t, uint8_t, uint8_t);
DECLARE_HCD(picom8_native_)
DECLARE_HCD(picom8_pio_)
bool picom8_pio_hcd_configure(uint8_t, uint32_t, const void *);

static bool active[2];
#define CALL(name, ...) (rhport == 0 ? picom8_native_##name(__VA_ARGS__) \
                                    : picom8_pio_##name(__VA_ARGS__))
#define ACTIVE (rhport < 2 && active[rhport])

bool hcd_configure(uint8_t rhport, uint32_t id, const void *config) {
    return rhport == 1 && picom8_pio_hcd_configure(rhport, id, config);
}

bool hcd_init(uint8_t rhport, const tusb_rhport_init_t *config) {
    if (rhport > 1 || active[0] || active[1]) return false;
    active[rhport] = CALL(hcd_init, rhport, config);
    return active[rhport];
}

bool hcd_deinit(uint8_t rhport) {
    if (!ACTIVE) return true;
    bool ok = CALL(hcd_deinit, rhport);
    if (ok) active[rhport] = false;
    return ok;
}

void hcd_port_reset(uint8_t rhport) {
    if (ACTIVE) CALL(hcd_port_reset, rhport);
}
void hcd_port_reset_end(uint8_t rhport) {
    if (ACTIVE) CALL(hcd_port_reset_end, rhport);
}
bool hcd_port_connect_status(uint8_t rhport) {
    return ACTIVE && CALL(hcd_port_connect_status, rhport);
}
tusb_speed_t hcd_port_speed_get(uint8_t rhport) {
    return ACTIVE ? CALL(hcd_port_speed_get, rhport) : TUSB_SPEED_INVALID;
}
void hcd_device_close(uint8_t rhport, uint8_t addr) {
    // TinyUSB removes device records after hcd_deinit. Hardware is already
    // released then, so late endpoint cleanup must stay within the stack.
    if (ACTIVE) CALL(hcd_device_close, rhport, addr);
}
uint32_t hcd_frame_number(uint8_t rhport) {
    return ACTIVE ? CALL(hcd_frame_number, rhport) : 0;
}
void hcd_int_enable(uint8_t rhport) {
    if (ACTIVE) CALL(hcd_int_enable, rhport);
}
void hcd_int_disable(uint8_t rhport) {
    if (ACTIVE) CALL(hcd_int_disable, rhport);
}
bool hcd_edpt_open(uint8_t rhport, uint8_t addr, const tusb_desc_endpoint_t *ep) {
    return ACTIVE && CALL(hcd_edpt_open, rhport, addr, ep);
}
bool hcd_edpt_xfer(uint8_t rhport, uint8_t addr, uint8_t ep,
                   uint8_t *buffer, uint16_t len) {
    return ACTIVE && CALL(hcd_edpt_xfer, rhport, addr, ep, buffer, len);
}
bool hcd_edpt_abort_xfer(uint8_t rhport, uint8_t addr, uint8_t ep) {
    return ACTIVE && CALL(hcd_edpt_abort_xfer, rhport, addr, ep);
}
bool hcd_setup_send(uint8_t rhport, uint8_t addr, const uint8_t *setup) {
    return ACTIVE && CALL(hcd_setup_send, rhport, addr, setup);
}
bool hcd_edpt_clear_stall(uint8_t rhport, uint8_t addr, uint8_t ep) {
    return ACTIVE && CALL(hcd_edpt_clear_stall, rhport, addr, ep);
}
#endif
