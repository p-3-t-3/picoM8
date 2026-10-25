#include "machine.h"
#include "menu.h"
#include "hid_keys.h"
#include "vga.h"
#include <assert.h>
#include <stdio.h>

static uint8_t fb[VGA_FB_H][VGA_FB_W];
static uint32_t frames;
static int menu_active, selected, nmi_requests, escape_only;
static machine_menu_result_t next_action;

uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return fb; }
uint32_t vga_frame_count(void) { assert(frames < 100); return frames++; }
void vga_menu_view(int active) { menu_active = active; }
uint32_t picom8_perf_fps_x10(void) { return 500; }
uint32_t picom8_perf_load_percent(void) { return 42; }
void usb_keyboard_host_task(void) {}
int usb_keyboard_input_usage_held(uint8_t usage) {
    if (escape_only) return usage == HID_ESC && frames >= 5 && frames <= 9;
    if (usage == HID_ENTER) return frames >= 5 && frames <= 9;
    // An unsupported NMI action must stay in the menu; then Esc closes it.
    return usage == HID_ESC && frames >= 15 && frames <= 19;
}

static void nmi(void) { ++nmi_requests; }
static machine_menu_result_t select_item(int index) {
    assert(index == 0);
    ++selected;
    return next_action;
}
static const machine_menu_item_t items[] = { { "NMI", NULL, NULL } };
static const machine_menu_t test_menu = { .items = items, .count = 1, .select = select_item };
static const machine_iface_t machine = { .name = "Ondra test", .menu = &test_menu, .nmi = nmi };
const machine_iface_t *const machine_list[] = { &machine };
const int machine_count = 1;

static void reset(machine_menu_result_t action) {
    frames = 0;
    selected = menu_active = nmi_requests = escape_only = 0;
    next_action = action;
}

int main(void) {
    reset(MACHINE_MENU_RESET);
    assert(menu_run_machine(&machine) == MENU_EXIT_RESET);
    assert(selected == 1 && !menu_active && !nmi_requests);
    reset(MACHINE_MENU_NMI);
    assert(menu_run_machine(&machine) == MENU_EXIT_NMI);
    assert(selected == 1 && !menu_active && !nmi_requests);
    // Menu code must not call CPU callbacks on the display/input core.
    // Pico/Pi dispatch the returned action after handing control back.
    machine.nmi();
    assert(nmi_requests == 1);
    reset(MACHINE_MENU_RESUME);
    assert(menu_run_machine(&machine) == MENU_EXIT_RESUME);
    assert(selected == 1 && !menu_active && !nmi_requests);
    reset(MACHINE_MENU_NMI);
    escape_only = 1;
    assert(menu_run_machine(&machine) == MENU_EXIT_RESUME);
    assert(!selected && !menu_active && !nmi_requests);
    reset(MACHINE_MENU_NMI);
    machine_iface_t no_nmi = machine;
    no_nmi.nmi = NULL;
    assert(menu_run_machine(&no_nmi) == MENU_EXIT_RESUME);
    assert(selected == 1 && !menu_active && !nmi_requests);
    puts("PASS: menu NMI handoff, normal resume, cancellation and unsupported-NMI guard");
}
