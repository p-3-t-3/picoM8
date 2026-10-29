#if PICOM8_KEYBOARD_AUTO_USB
#include <stdio.h>
#include <string.h>
#include "fb_draw.h"
#include "usb_keyboard_detect_screen.h"

static const char *probe_text(uint8_t result) {
    switch (result) {
    case USB_KEYBOARD_PROBE_CHECKING: return "checking";
    case USB_KEYBOARD_PROBE_TIMEOUT: return "no keyboard / timeout";
    case USB_KEYBOARD_PROBE_FAILED: return "host init failed";
    case USB_KEYBOARD_PROBE_READY: return "keyboard ready";
    default: return "waiting";
    }
}

static void draw_line(int y, const char *text, uint8_t color) {
    char padded[49];
    memset(padded, ' ', 48);
    size_t len = strlen(text);
    if (len > 48) len = 48;
    memcpy(padded, text, len);
    padded[48] = 0;
    // Write each pixel once, including the background of old characters.
    fb_draw_text(16, y, padded, color, C_BG, 1, 1);
}

void usb_keyboard_detect_draw(const usb_keyboard_host_status_t *status) {
    static bool initialized;
    char line[64];
    fb_draw_begin();
    if (!initialized) {
        fb_fill_rect(0, 0, VGA_FB_W, VGA_FB_H, C_BG);
        fb_draw_text(16, 24, "USB KEYBOARD", C_ACCENT, C_BG, 2, 0);
        fb_draw_text(16, 48, "Automatic port detection", C_TEXT, C_BG, 1, 0);
        fb_draw_text(16, 112, "GPIO wiring: GP14 D+ / GP15 D-", C_DIM, C_BG, 1, 0);
        initialized = true;
    }
    snprintf(line, sizeof(line), "Native USB: %s", probe_text(status->probe_result[0]));
    draw_line(80, line, C_TEXT);
    snprintf(line, sizeof(line), "GPIO USB:   %s", probe_text(status->probe_result[1]));
    draw_line(96, line, C_TEXT);
    if (status->hid_mounted) {
        snprintf(line, sizeof(line), "Selected: %s", status->backend
                 ? "GPIO USB keyboard" : "native USB keyboard");
        draw_line(144, line, C_ACCENT);
        draw_line(160, "", C_TEXT);
        draw_line(176, "Starting picoM8...", C_TEXT);
        draw_line(192, "", C_DIM);
        draw_line(208, "", C_DIM);
    } else {
        snprintf(line, sizeof(line), "Attempt %lu: %s (%lu.%lus)",
                 (unsigned long)status->probe_attempt,
                 status->backend ? "GPIO USB" : "native USB",
                 (unsigned long)(status->probe_remaining_ms / 1000u),
                 (unsigned long)((status->probe_remaining_ms / 100u) % 10u));
        draw_line(144, line, C_ACCENT);
        if (!status->host_started) {
            snprintf(line, sizeof(line), "Controller unavailable; will retry");
        } else if (status->port_connected) {
            snprintf(line, sizeof(line), "Device connected, USB enum state: %u",
                     status->tuh_enum_state);
        } else {
            snprintf(line, sizeof(line), "Waiting for a USB keyboard...");
        }
        draw_line(160, line, C_TEXT);
        draw_line(176, "", C_TEXT);
        draw_line(192, "No keyboard? Both ports keep retrying.", C_DIM);
        draw_line(208, "The boot logo follows detection.", C_DIM);
    }
}
#endif
