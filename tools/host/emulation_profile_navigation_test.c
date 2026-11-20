#include "machine.h"
#include "menu.h"
#include "hid_keys.h"
#include "vga.h"
#include <assert.h>
#include <stdio.h>

static uint8_t framebuffer[VGA_FB_H][VGA_FB_W], keys[8];
static uint32_t frames;
static unsigned key_count, profiles, selected;
static int menu_active;
uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return framebuffer; }
uint32_t vga_frame_count(void) { assert(frames < 500); return frames++; }
void vga_menu_view(int active) { menu_active = active; }
#if PICOM8_ENABLE_SCANLINES
int vga_get_scanlines(void) { return 0; }
void vga_set_scanlines(int enabled) { (void)enabled; }
#endif
void usb_keyboard_host_task(void) {}
uint32_t picom8_perf_fps_x10(void) { return 500; }
uint32_t picom8_perf_load_percent(void) { return 42; }
void emuprof_show_menu(void) { assert(menu_active); ++profiles; }
int usb_keyboard_input_usage_held(uint8_t usage) {
    if (frames < 5) return 0;
    uint32_t elapsed = frames - 5;
    unsigned index = elapsed / 12;
    return index < key_count && elapsed % 12 < 4 && keys[index] == usage;
}
static machine_menu_result_t select_item(int index) {
    assert(index == 1); ++selected; return MACHINE_MENU_RESUME;
}
static const machine_menu_item_t items[] = {{"Media", NULL, NULL}, {"Display", NULL, NULL}};
static const machine_menu_t machine_menu = {.items = items, .count = 2, .select = select_item, .reset_before = 1};
static const machine_iface_t machine = {.name = "Profile navigation", .menu = &machine_menu};
const machine_iface_t *const machine_list[] = {&machine};
const int machine_count = 1;
int main(void) {
    keys[0] = HID_UP; keys[1] = HID_UP; keys[2] = HID_ENTER; keys[3] = HID_ESC; key_count = 4;
    assert(menu_run_machine(&machine) == MENU_EXIT_RESUME);
    assert(profiles == 1 && !selected && !menu_active);
    frames = 0; keys[0] = HID_DOWN; keys[1] = HID_DOWN; keys[2] = HID_ENTER; key_count = 3;
    assert(menu_run_machine(&machine) == MENU_EXIT_RESUME);
    assert(profiles == 1 && selected == 1 && !menu_active);
    puts("8080 profile navigation: report entry, resume and inserted Reset preserve machine item IDs");
    return 0;
}
