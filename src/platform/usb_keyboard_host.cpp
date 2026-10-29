#include "usb_keyboard_host.h"

#include <string.h>

#if defined(PICOM8_KEYBOARD_MATRIX) && PICOM8_KEYBOARD_MATRIX && \
    defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB
#error "Matrix keyboard and PIO-USB both claim GP14/GP15: pick one"
#endif

#if defined(PICOM8_KEYBOARD_MATRIX) && PICOM8_KEYBOARD_MATRIX

// Maticová klávesnice desky. Scanner je ve matrix_keyboard.c, tady je jen
// napojení na stejné rozhraní, jaké má USB host a PS/2.
#include "matrix_keyboard.h"

extern "C" void usb_keyboard_host_init(void) { matrix_keyboard_init(); }
extern "C" void usb_keyboard_host_task(void) { matrix_keyboard_task(); }
extern "C" void usb_keyboard_host_get_status(
        usb_keyboard_host_status_t *status) {
    if (!status) return;
    memset(status, 0, sizeof *status);
    status->host_started = 1;
    status->hid_mounted = 1;
}

#elif defined(PICOM8_KEYBOARD_PS2) && PICOM8_KEYBOARD_PS2

#include <Arduino.h>
#include "hardware/gpio.h"
#include "hardware/sync.h"

extern "C" {
#include "usb_keyboard_input.h"
}

#ifndef PICOM8_PS2_CLOCK_PIN
#define PICOM8_PS2_CLOCK_PIN 14
#endif

#ifndef PICOM8_PS2_DATA_PIN
#define PICOM8_PS2_DATA_PIN 15
#endif

#ifndef PICOM8_PS2_INIT
#define PICOM8_PS2_INIT 1
#endif

#define HID_MOD_LCTRL   0x01
#define HID_MOD_LSHIFT  0x02
#define HID_MOD_LALT    0x04
#define HID_MOD_RCTRL   0x10
#define HID_MOD_RSHIFT  0x20
#define HID_MOD_RALT    0x40

#define PS2_CMD_ENABLE  0xF4
#define PS2_CMD_RESET   0xFF
#define PS2_RESP_ACK    0xFA
#define PS2_RESP_BAT_OK 0xAA

static volatile uint8_t rx_buf[32];
static volatile uint8_t rx_head;
static volatile uint8_t rx_tail;
static volatile uint8_t bit_index;
static volatile uint8_t rx_byte;
static volatile uint8_t rx_parity;
static volatile uint32_t last_edge_us;

static volatile uint8_t tx_active;
static volatile uint8_t tx_done;
static volatile uint8_t tx_ack_ok;
static volatile uint8_t tx_bit_index;
static volatile uint8_t tx_shift;
static volatile uint8_t tx_parity;

static uint8_t modifiers;
static uint8_t keycodes[6];
static uint8_t break_pending;
static uint8_t extended_pending;
static uint8_t pause_skip;

static void publish_report(void) {
    usb_keyboard_input_set_report(modifiers, keycodes);
}

static void ring_push(uint8_t value) {
    uint8_t next = (uint8_t)((rx_head + 1u) & 31u);
    if (next == rx_tail) return;
    rx_buf[rx_head] = value;
    rx_head = next;
}

static void ring_clear(void) {
    uint32_t flags = save_and_disable_interrupts();
    rx_head = 0;
    rx_tail = 0;
    restore_interrupts(flags);
}

static int ring_pop(uint8_t *value) {
    uint32_t flags = save_and_disable_interrupts();
    if (rx_head == rx_tail) {
        restore_interrupts(flags);
        return 0;
    }
    *value = rx_buf[rx_tail];
    rx_tail = (uint8_t)((rx_tail + 1u) & 31u);
    restore_interrupts(flags);
    return 1;
}

static int odd_parity_ok(uint8_t data, uint8_t parity) {
    uint8_t ones = parity & 1u;
    for (int i = 0; i < 8; ++i)
        ones ^= (uint8_t)((data >> i) & 1u);
    return ones == 1u;
}

static void ps2_drive_low(uint pin) {
    gpio_put(pin, 0);
    gpio_set_dir(pin, GPIO_OUT);
}

static void ps2_release(uint pin) {
    gpio_set_dir(pin, GPIO_IN);
    gpio_pull_up(pin);
}

static void ps2_write_data(uint8_t bit) {
    if (bit)
        ps2_release(PICOM8_PS2_DATA_PIN);
    else
        ps2_drive_low(PICOM8_PS2_DATA_PIN);
}

static void ps2_gpio_irq(uint gpio, uint32_t events) {
    if (gpio != PICOM8_PS2_CLOCK_PIN ||
        (events & GPIO_IRQ_EDGE_FALL) == 0)
        return;

    if (tx_active) {
        if (tx_bit_index <= 8) {
            uint8_t bit = tx_shift & 1u;
            ps2_write_data(bit);
            tx_parity ^= bit;
            tx_shift >>= 1;
        } else if (tx_bit_index == 9) {
            ps2_write_data((uint8_t)((tx_parity ^ 1u) & 1u));
        } else if (tx_bit_index == 10) {
            ps2_release(PICOM8_PS2_DATA_PIN);
        } else {
            tx_ack_ok = gpio_get(PICOM8_PS2_DATA_PIN) ? 0u : 1u;
            tx_active = 0;
            tx_done = 1;
            tx_bit_index = 0;
            ps2_release(PICOM8_PS2_DATA_PIN);
            return;
        }
        ++tx_bit_index;
        return;
    }

    uint32_t now = time_us_32();
    if (now - last_edge_us > 2500u) {
        bit_index = 0;
        rx_byte = 0;
        rx_parity = 0;
    }
    last_edge_us = now;

    uint8_t bit = gpio_get(PICOM8_PS2_DATA_PIN) ? 1u : 0u;
    if (bit_index == 0) {
        if (bit != 0) return;
        rx_byte = 0;
        rx_parity = 0;
        bit_index = 1;
    } else if (bit_index <= 8) {
        rx_byte |= (uint8_t)(bit << (bit_index - 1));
        ++bit_index;
    } else if (bit_index == 9) {
        rx_parity = bit;
        ++bit_index;
    } else {
        if (bit && odd_parity_ok(rx_byte, rx_parity))
            ring_push(rx_byte);
        bit_index = 0;
    }
}

static void press_usage(uint8_t usage) {
    if (!usage) return;
    for (uint8_t i = 0; i < sizeof keycodes; ++i)
        if (keycodes[i] == usage) return;
    for (uint8_t i = 0; i < sizeof keycodes; ++i) {
        if (!keycodes[i]) {
            keycodes[i] = usage;
            return;
        }
    }
}

static void release_usage(uint8_t usage) {
    for (uint8_t i = 0; i < sizeof keycodes; ++i)
        if (keycodes[i] == usage) keycodes[i] = 0;
}

static uint8_t scancode_to_hid(uint8_t code, uint8_t extended,
                               uint8_t *modifier) {
    *modifier = 0;
    if (extended) {
        switch (code) {
            case 0x11: *modifier = HID_MOD_RALT; return 0;
            case 0x14: *modifier = HID_MOD_RCTRL; return 0;
            case 0x5A: return 0x58; // keypad Enter
            case 0x6B: return 0x50; // Left
            case 0x72: return 0x51; // Down
            case 0x74: return 0x4F; // Right
            case 0x75: return 0x52; // Up
            default: return 0;
        }
    }

    switch (code) {
        case 0x12: *modifier = HID_MOD_LSHIFT; return 0;
        case 0x59: *modifier = HID_MOD_RSHIFT; return 0;
        case 0x14: *modifier = HID_MOD_LCTRL; return 0;
        case 0x11: *modifier = HID_MOD_LALT; return 0;

        case 0x1C: return 0x04; // A
        case 0x32: return 0x05; // B
        case 0x21: return 0x06; // C
        case 0x23: return 0x07; // D
        case 0x24: return 0x08; // E
        case 0x2B: return 0x09; // F
        case 0x34: return 0x0A; // G
        case 0x33: return 0x0B; // H
        case 0x43: return 0x0C; // I
        case 0x3B: return 0x0D; // J
        case 0x42: return 0x0E; // K
        case 0x4B: return 0x0F; // L
        case 0x3A: return 0x10; // M
        case 0x31: return 0x11; // N
        case 0x44: return 0x12; // O
        case 0x4D: return 0x13; // P
        case 0x15: return 0x14; // Q
        case 0x2D: return 0x15; // R
        case 0x1B: return 0x16; // S
        case 0x2C: return 0x17; // T
        case 0x3C: return 0x18; // U
        case 0x2A: return 0x19; // V
        case 0x1D: return 0x1A; // W
        case 0x22: return 0x1B; // X
        case 0x35: return 0x1C; // Y
        case 0x1A: return 0x1D; // Z

        case 0x66: return 0x2A; // Backspace
        case 0x76: return 0x29; // Escape
        case 0x29: return 0x2C; // Space
        case 0x58: return 0x39; // Caps Lock
        case 0x7E: return 0x47; // Scroll Lock -> emulator menu
        case 0x5A: return 0x28; // Enter

        case 0x09: return 0x43; // F10
        case 0x78: return 0x44; // F11
        case 0x07: return 0x45; // F12

        case 0x70: return 0x62; // keypad 0
        case 0x72: return 0x5A; // keypad 2
        case 0x6B: return 0x5C; // keypad 4
        case 0x74: return 0x5E; // keypad 6
        case 0x75: return 0x60; // keypad 8
        default: return 0;
    }
}

static void process_scancode(uint8_t code) {
    if (pause_skip) {
        --pause_skip;
        return;
    }
    if (code == 0xE1) {
        pause_skip = 7;
        break_pending = 0;
        extended_pending = 0;
        return;
    }
    if (code == 0xE0) {
        extended_pending = 1;
        return;
    }
    if (code == 0xF0) {
        break_pending = 1;
        return;
    }
    if (code == 0xAA || code == 0xFA) return;

    uint8_t modifier;
    uint8_t usage = scancode_to_hid(code, extended_pending, &modifier);
    if (break_pending) {
        if (modifier) modifiers &= (uint8_t)~modifier;
        else release_usage(usage);
    } else {
        if (modifier) modifiers |= modifier;
        else press_usage(usage);
    }

    break_pending = 0;
    extended_pending = 0;
    publish_report();
}

static int ps2_wait_pin(uint pin, uint8_t level, uint32_t timeout_us) {
    uint32_t start = time_us_32();
    while (time_us_32() - start < timeout_us) {
        if ((gpio_get(pin) ? 1u : 0u) == level) return 1;
        tight_loop_contents();
    }
    return 0;
}

static int ps2_wait_byte(uint8_t expected, uint32_t timeout_us) {
    uint8_t value;
    uint32_t start = time_us_32();
    while (time_us_32() - start < timeout_us) {
        if (ring_pop(&value)) {
            if (value == expected) return 1;
        }
        tight_loop_contents();
    }
    return 0;
}

static void ps2_reset_state(void) {
    uint32_t flags = save_and_disable_interrupts();
    bit_index = 0;
    rx_byte = 0;
    rx_parity = 0;
    tx_active = 0;
    tx_done = 0;
    tx_ack_ok = 0;
    tx_bit_index = 0;
    tx_shift = 0;
    tx_parity = 0;
    break_pending = 0;
    extended_pending = 0;
    pause_skip = 0;
    modifiers = 0;
    for (uint8_t i = 0; i < sizeof keycodes; ++i)
        keycodes[i] = 0;
    restore_interrupts(flags);
    ring_clear();
}

static int ps2_send_command(uint8_t command) {
    gpio_set_irq_enabled(PICOM8_PS2_CLOCK_PIN, GPIO_IRQ_EDGE_FALL, false);
    ring_clear();
    bit_index = 0;
    rx_byte = 0;
    rx_parity = 0;

    ps2_release(PICOM8_PS2_DATA_PIN);
    ps2_release(PICOM8_PS2_CLOCK_PIN);
    if (!ps2_wait_pin(PICOM8_PS2_CLOCK_PIN, 1, 10000) ||
        !ps2_wait_pin(PICOM8_PS2_DATA_PIN, 1, 10000)) {
        gpio_set_irq_enabled(PICOM8_PS2_CLOCK_PIN, GPIO_IRQ_EDGE_FALL, true);
        return 0;
    }

    ps2_drive_low(PICOM8_PS2_CLOCK_PIN);
    delayMicroseconds(120);
    ps2_drive_low(PICOM8_PS2_DATA_PIN);

    tx_shift = command;
    tx_parity = 0;
    tx_bit_index = 1;
    tx_ack_ok = 0;
    tx_done = 0;
    tx_active = 1;

    gpio_acknowledge_irq(PICOM8_PS2_CLOCK_PIN, GPIO_IRQ_EDGE_FALL);
    gpio_set_irq_enabled(PICOM8_PS2_CLOCK_PIN, GPIO_IRQ_EDGE_FALL, true);
    ps2_release(PICOM8_PS2_CLOCK_PIN);

    uint32_t start = time_us_32();
    while (!tx_done && time_us_32() - start < 20000u)
        tight_loop_contents();

    if (!tx_done) {
        tx_active = 0;
        tx_bit_index = 0;
    }
    ps2_release(PICOM8_PS2_DATA_PIN);
    ps2_release(PICOM8_PS2_CLOCK_PIN);
    return tx_done && tx_ack_ok;
}

static void ps2_keyboard_init_sequence(void) {
#if PICOM8_PS2_INIT
    if (ps2_send_command(PS2_CMD_RESET)) {
        (void)ps2_wait_byte(PS2_RESP_ACK, 100000);
        (void)ps2_wait_byte(PS2_RESP_BAT_OK, 800000);
    }
    if (ps2_send_command(PS2_CMD_ENABLE))
        (void)ps2_wait_byte(PS2_RESP_ACK, 100000);
    ps2_reset_state();
    publish_report();
#endif
}

extern "C" void usb_keyboard_host_init(void) {
    gpio_init(PICOM8_PS2_CLOCK_PIN);
    gpio_init(PICOM8_PS2_DATA_PIN);
    ps2_release(PICOM8_PS2_CLOCK_PIN);
    ps2_release(PICOM8_PS2_DATA_PIN);
    gpio_set_irq_enabled_with_callback(PICOM8_PS2_CLOCK_PIN,
                                       GPIO_IRQ_EDGE_FALL, true,
                                       ps2_gpio_irq);
    ps2_keyboard_init_sequence();
    publish_report();
}

extern "C" void usb_keyboard_host_task(void) {
    uint8_t code;
    while (ring_pop(&code))
        process_scancode(code);
}

extern "C" void usb_keyboard_host_get_status(
        usb_keyboard_host_status_t *status) {
    if (!status) return;
    memset(status, 0, sizeof *status);
    status->host_started = 1;
    status->hid_mounted = 1;
}

#elif defined(PICOM8_ENABLE_USB_HOST) && PICOM8_ENABLE_USB_HOST

#include <Arduino.h>
#include "pico/time.h"
#include "tusb.h"
#include "host/hcd.h"

#if defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "pio_usb.h"
#endif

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
#define PICOM8_USB_HID_ABORT_MS 0u
#endif

#ifndef PICOM8_USB_MANUAL_SOF
#define PICOM8_USB_MANUAL_SOF 0
#endif

#if defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB
#define PICOM8_USB_RHPORT 1
#else
#define PICOM8_USB_RHPORT 0
#endif

#ifndef PICOM8_USB_PROBE_MS
#define PICOM8_USB_PROBE_MS 4000u
#endif

static uint8_t keyboard_rhport = PICOM8_USB_RHPORT;
#if PICOM8_KEYBOARD_AUTO_USB
static uint32_t probe_started_ms;
#endif
static bool host_started;
static volatile usb_keyboard_host_status_t host_status;
static uint8_t keyboard_dev_addr;
static uint8_t keyboard_instance;
static bool keyboard_mounted;
static bool keyboard_receive_pending;
static uint32_t keyboard_receive_start_ms;
#if defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB && PICOM8_USB_MANUAL_SOF
static uint32_t next_sof_us;
#endif

static uint32_t now_ms32(void) {
    return (uint32_t)(time_us_64() / 1000u);
}

static uint32_t host_frame_number(void) {
#if defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB
    return host_started && keyboard_rhport == 1 ? pio_usb_host_get_frame_number() : 0;
#else
    return 0;
#endif
}

static void update_host_debug_state(void) {
    host_status.frame_count = host_frame_number();
    host_status.receive_pending = keyboard_receive_pending ? 1u : 0u;
    host_status.pending_age_ms = keyboard_receive_pending
            ? (now_ms32() - keyboard_receive_start_ms)
            : 0u;
#if defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB
    host_status.dp_state = keyboard_rhport == 1 && gpio_get(PICOM8_USB_DP_PIN);
    host_status.dm_state = keyboard_rhport == 1 && gpio_get(PICOM8_USB_DP_PIN + 1u);
#endif
}

static void service_pio_usb_frame(void) {
#if defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB && PICOM8_USB_MANUAL_SOF
    if (keyboard_rhport != 1) return;
    uint32_t now = time_us_32();
    if ((int32_t)(now - next_sof_us) < 0) return;
    next_sof_us = now + 1000u;
    pio_usb_host_frame();
    update_host_debug_state();
#endif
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
#if defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB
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
#if PICOM8_USB_MANUAL_SOF
        pio_cfg.skip_alarm_pool = true;
#endif
        if (!tuh_configure(keyboard_rhport,
                           TUH_CFGID_RPI_PIO_USB_CONFIGURATION, &pio_cfg))
            return false;
    }
#endif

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
#if PICOM8_KEYBOARD_AUTO_USB
    probe_started_ms = now_ms32();
    ++host_status.probe_attempt;
    host_status.probe_result[keyboard_rhport] = host_started
        ? USB_KEYBOARD_PROBE_CHECKING : USB_KEYBOARD_PROBE_FAILED;
#endif
}

extern "C" void usb_keyboard_host_init(void) {
#if PICOM8_KEYBOARD_AUTO_USB
    keyboard_rhport = 0;
    host_status.auto_detect = 1;
#endif
    start_probe();
}

#if PICOM8_KEYBOARD_AUTO_USB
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
#endif

extern "C" void usb_keyboard_host_task(void) {
    if (host_started) {
        host_status.task_phase = 1;
        ++host_status.task_count;
        host_status.task_phase = 2;
        service_pio_usb_frame();
        host_status.task_phase = 3;
        tuh_task_ext(0, false);
        host_status.task_phase = 4;
        if (keyboard_receive_pending)
            check_keyboard_receive();
        else
            start_keyboard_receive();
        host_status.task_phase = 0;
    }
#if PICOM8_KEYBOARD_AUTO_USB
    check_probe();
#endif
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
#if PICOM8_KEYBOARD_AUTO_USB
        host_status.probe_result[keyboard_rhport] = USB_KEYBOARD_PROBE_READY;
#endif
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
#if PICOM8_KEYBOARD_AUTO_USB
    // Resume searching on unplug, including a keyboard moved to the other port.
    probe_started_ms = now_ms32() - PICOM8_USB_PROBE_MS;
#endif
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
#if defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB
    status->dp_state = keyboard_rhport == 1 && gpio_get(PICOM8_USB_DP_PIN);
    status->dm_state = keyboard_rhport == 1 && gpio_get(PICOM8_USB_DP_PIN + 1u);
#else
    status->dp_state = host_status.dp_state;
    status->dm_state = host_status.dm_state;
#endif
    status->task_phase = host_status.task_phase;
    status->tuh_phase = picondra_tuh_phase;
    status->tuh_event = picondra_tuh_event;
    status->tuh_dev_addr = picondra_tuh_dev_addr;
    status->tuh_ep_addr = picondra_tuh_ep_addr;
    status->tuh_enum_state = picondra_tuh_enum_state;
    status->dev_addr = host_status.dev_addr;
    status->instance = host_status.instance;
    status->auto_detect = host_status.auto_detect;
    status->backend = keyboard_rhport;
    status->port_connected = host_started && hcd_port_connect_status(keyboard_rhport);
    status->probe_result[0] = host_status.probe_result[0];
    status->probe_result[1] = host_status.probe_result[1];
    status->probe_attempt = host_status.probe_attempt;
    status->probe_remaining_ms = 0;
#if PICOM8_KEYBOARD_AUTO_USB
    uint32_t elapsed = now_ms32() - probe_started_ms;
    if (!keyboard_mounted && elapsed < PICOM8_USB_PROBE_MS)
        status->probe_remaining_ms = PICOM8_USB_PROBE_MS - elapsed;
#endif
}

#else

extern "C" void usb_keyboard_host_init(void) {}
extern "C" void usb_keyboard_host_task(void) {}
extern "C" void usb_keyboard_host_get_status(
        usb_keyboard_host_status_t *status) {
    if (!status) return;
    memset(status, 0, sizeof *status);
}

#endif
