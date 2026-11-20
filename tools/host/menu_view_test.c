#include "machine.h"
#include "menu.h"
#include "hid_keys.h"
#include "vga.h"
#include "fb_draw.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { ITEM_COUNT = 40, TOTAL_COUNT = ITEM_COUNT + 2 + PICOM8_ENABLE_SCANLINES,
       MAX_FRAMES = 2048 };
static uint8_t fb[VGA_FB_H][VGA_FB_W];
static uint8_t header[40][VGA_FB_W];
static uint32_t frames, snapshots[MAX_FRAMES];
static int compare_snapshots, snapshot_count, menu_active, selected_item;
static int check_header, row_calls, largest_row;
static uint8_t keys[128];
static int key_count;
static machine_menu_item_t items[ITEM_COUNT];
static char labels[ITEM_COUNT][20];

uint8_t (*vga_framebuffer(void))[VGA_FB_W] { return fb; }
uint32_t picom8_perf_fps_x10(void) { return 500; }
uint32_t picom8_perf_load_percent(void) { return 42; }
void vga_menu_view(int active) { menu_active = active; }
#if PICOM8_ENABLE_SCANLINES
static int scanlines_enabled, scanlines_changes;
int vga_get_scanlines(void) { return scanlines_enabled; }
void vga_set_scanlines(int enabled) {
    assert(menu_active);
    scanlines_enabled = enabled != 0;
    ++scanlines_changes;
}
#endif
void usb_keyboard_host_task(void) {}

uint32_t vga_frame_count(void) {
    assert(frames < MAX_FRAMES);
    // Every completed draw has exactly one compact selection, entirely
    // inside the content area, and leaves the footer divider unobscured.
    const uint8_t amber = VGA_RGB4(3, 2, 0);
    int top = -1, pixels = 0;
    for (int y = 47; y < 236; ++y) {
        if (fb[y][8] == amber) {
            if (top < 0) top = y;
            ++pixels;
        }
    }
    assert(pixels == 13 && top >= 51 && top <= 211);
    assert((top - 51) % 16 == 0);
    for (int y = 226; y < 236; ++y) assert(fb[y][8] == C_BG);
    for (int x = 8; x < VGA_FB_W - 8; ++x) assert(fb[236][x] == C_ACCENT);
    if (check_header) {
        if (!frames) memcpy(header, fb, sizeof header);
        else assert(memcmp(header, fb, sizeof header) == 0);
    }

    // Runtime rows and list rows must have identical geometry and dirty
    // redraw behavior. Ignore the intentionally different header/footer
    // and runtime detail column when comparing their framebuffer traces.
    uint32_t hash = 2166136261u;
    for (int y = 47; y < 236; ++y)
        for (int x = 8; x < 100; ++x)
            hash = (hash ^ fb[y][x]) * 16777619u;
    if (compare_snapshots) {
        assert(frames < (uint32_t)snapshot_count);
        assert(snapshots[frames] == hash);
    } else snapshots[frames] = hash;
    return frames++;
}

int usb_keyboard_input_usage_held(uint8_t usage) {
    if (frames < 5) return 0;
    uint32_t elapsed = frames - 5;
    unsigned index = elapsed / 12;
    return index < (unsigned)key_count && elapsed % 12 < 4 && keys[index] == usage;
}

static machine_menu_result_t select_item(int index) {
    selected_item = index;
    return MACHINE_MENU_RESUME;
}
static const machine_menu_t test_menu = {
    .items = items, .count = ITEM_COUNT, .select = select_item
};
static const machine_iface_t machine = { .name = "Menu test", .menu = &test_menu };
const machine_iface_t *const machine_list[] = { &machine };
const int machine_count = 1;

static void list_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    ++row_calls;
    if (index > largest_row) largest_row = index;
    const char *label = index < ITEM_COUNT ? labels[index]
#if PICOM8_ENABLE_SCANLINES
        : index == ITEM_COUNT ? "Scanlines"
#endif
        : index == TOTAL_COUNT - 2 ? "Reset" : "Restart picoM8";
    snprintf(line, size, "%s", label);
}

static const char *grouped_labels[] = {
    "EPROM", "BIN", "TAPE", "Uložit změny", "Monitor",
#if PICOM8_ENABLE_SCANLINES
    "Scanlines",
#endif
    "NMI", "Reset", "Snapshot", "Restart picoM8"
};
static void grouped_row(int index, char *line, size_t size, void *ctx) {
    (void)ctx;
    snprintf(line, size, "%s", grouped_labels[index]);
}

static void reset(void) {
    frames = 0;
    menu_active = 0;
    selected_item = -1;
    row_calls = 0;
    largest_row = -1;
    check_header = 1;
    compare_snapshots = 0;
    key_count = 0;
    memset(fb, 0xFF, sizeof fb);
}
static void press(uint8_t usage) {
    assert(key_count < (int)sizeof keys);
    keys[key_count++] = usage;
}
static void scroll_to_late_item(void) {
    // Up from the first row wraps to the last, then scrolls upward.
    for (int i = 0; i < TOTAL_COUNT - 35; ++i) press(HID_UP);
    press(HID_ENTER);
}

int main(void) {
    for (int i = 0; i < ITEM_COUNT; ++i) {
        snprintf(labels[i], sizeof labels[i], "Item %02d", i);
        items[i].label = labels[i];
    }

    // An Ondra-sized menu fits, including its final common action.
    machine_menu_t small_menu = test_menu;
    small_menu.count = 6;
    machine_iface_t small_machine = machine;
    small_machine.menu = &small_menu;
    reset();
    press(HID_UP);
    press(HID_ESC);
    assert(menu_run_machine(&small_machine) == MENU_EXIT_RESUME);
    assert(!menu_active && selected_item == -1);
    assert(fb[163 + 16 * PICOM8_ENABLE_SCANLINES][8] == VGA_RGB4(3, 2, 0));

    reset();
    scroll_to_late_item();
    assert(menu_run_machine(&machine) == MENU_EXIT_RESUME);
    assert(selected_item == 35 && !menu_active); // items beyond the first viewport
    snapshot_count = (int)frames;

    reset();
    compare_snapshots = 1;
    scroll_to_late_item();
    assert(menu_select_list("List test", "Item", TOTAL_COUNT, 0,
                            list_row, NULL, MENU_FLAG_CANCEL) == 35);
    assert(frames == (uint32_t)snapshot_count && largest_row == TOTAL_COUNT - 1);

    // Moving within a fixed viewport redraws two rows, not the whole list.
    reset();
    press(HID_DOWN);
    press(HID_ENTER);
    assert(menu_select_list("List test", "Item", TOTAL_COUNT, 0,
                            list_row, NULL, MENU_FLAG_CANCEL) == 1);
    assert(row_calls == 13 && largest_row == 10);

    // Reset/restart remain reachable after a long list and cancellation
    // restores the runtime viewport even after a submenu overwrote it.
    reset();
    check_header = 0;
    press(HID_UP); // restart (last)
    press(HID_UP); // reset (penultimate)
    press(HID_ENTER);
    press(HID_ESC); // cancel reset confirmation
    press(HID_DOWN); // restart
    press(HID_ENTER);
    press(HID_ESC); // cancel restart confirmation
    press(HID_UP); // reset again
    press(HID_ENTER);
    press(HID_DOWN); // the single machine reset action
    press(HID_ENTER);
    assert(menu_run_machine(&machine) == MENU_EXIT_RESET);
    assert(!menu_active && selected_item == -1);

    // Reset confirmation has exactly No/Yes: Up from No wraps to Yes.
    reset();
    check_header = 0;
    press(HID_UP);
    press(HID_UP);
    press(HID_ENTER);
    press(HID_UP);
    press(HID_ENTER);
    assert(menu_run_machine(&machine) == MENU_EXIT_RESET);
    assert(!menu_active && selected_item == -1);

    reset();
    assert(menu_select_list("Empty", "Item", 0, 0, list_row, NULL, 0) == MENU_NONE);
    assert(!frames && !row_calls);
    reset();
    press(HID_ESC);
    assert(menu_select_list("List test", "Item", TOTAL_COUNT, 999,
                            list_row, NULL, MENU_FLAG_CANCEL) == MENU_NONE);
    assert(row_calls == 11 && largest_row == 10);
#if PICOM8_ENABLE_SCANLINES
    // The shared display option is available in each computer's own menu.
    const char *names[] = { "Ondra", "PMD 85", "MSX1", "SORD M5" };
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; ++i) {
        small_machine.name = names[i];
        scanlines_enabled = scanlines_changes = 0;
        reset();
        press(HID_UP); press(HID_UP); press(HID_UP); // Scanlines before Reset/Restart.
        press(HID_ENTER); press(HID_ESC);
        assert(menu_run_machine(&small_machine) == MENU_EXIT_RESUME);
        assert(scanlines_enabled && scanlines_changes == 1 && !menu_active);
        reset(); press(HID_ESC);
        assert(menu_run_machine(&small_machine) == MENU_EXIT_RESUME);
        assert(scanlines_enabled && scanlines_changes == 1); // Reopening preserves On.
        reset();
        press(HID_UP); press(HID_UP); press(HID_UP);
        press(HID_ENTER); press(HID_ESC);
        assert(menu_run_machine(&small_machine) == MENU_EXIT_RESUME);
        assert(!scanlines_enabled && scanlines_changes == 2 && !menu_active);
    }
    puts("PASS: Scanlines On/Off in all four runtime menus, with state retained on reopen");
#endif
    // Insert shared controls into an Ondra-style menu, keeping the callback
    // indices stable. Compare every rendered label with the requested order.
    const char *own_labels[] = { "EPROM", "BIN", "TAPE", "Uložit změny", "Monitor", "NMI", "Snapshot" };
    for (unsigned i = 0; i < sizeof own_labels / sizeof own_labels[0]; ++i)
        items[i].label = own_labels[i];
    machine_menu_t grouped_menu = test_menu;
    grouped_menu.count = 7;
    grouped_menu.scanlines_before = 5;
    grouped_menu.reset_before = 6;
    machine_iface_t grouped_machine = machine;
    grouped_machine.menu = &grouped_menu;
    reset();
    press(HID_UP); press(HID_UP); press(HID_ENTER); // Snapshot before Restart.
    assert(menu_run_machine(&grouped_machine) == MENU_EXIT_RESUME);
    assert(selected_item == 6 && !menu_active);
    snapshot_count = (int)frames;
    reset(); compare_snapshots = 1;
    press(HID_UP); press(HID_UP); press(HID_ENTER);
    assert(menu_select_list("Grouped", "Item", 9 + PICOM8_ENABLE_SCANLINES, 0,
                            grouped_row, NULL, MENU_FLAG_CANCEL) == 7 + PICOM8_ENABLE_SCANLINES);
    assert(frames == (uint32_t)snapshot_count);

    reset(); check_header = 0;
    press(HID_UP); press(HID_UP); press(HID_UP); // Reset precedes Snapshot.
    press(HID_ENTER); press(HID_DOWN); press(HID_ENTER);
    assert(menu_run_machine(&grouped_machine) == MENU_EXIT_RESET);
    assert(!menu_active && selected_item == -1);
    reset();
    for (int i = 0; i < 4; ++i) press(HID_UP); // NMI precedes Reset.
    press(HID_ENTER);
    assert(menu_run_machine(&grouped_machine) == MENU_EXIT_RESUME);
    assert(selected_item == 5 && !menu_active);
#if PICOM8_ENABLE_SCANLINES
    scanlines_enabled = scanlines_changes = 0;
    reset();
    for (int i = 0; i < 5; ++i) press(HID_DOWN);
    press(HID_ENTER); press(HID_ESC);
    assert(menu_run_machine(&grouped_machine) == MENU_EXIT_RESUME);
    assert(scanlines_enabled && scanlines_changes == 1 && selected_item == -1);
#endif
    puts("PASS: grouped media/display/actions/snapshot order, stable callbacks and shared controls");
    puts("PASS: compact shared viewport, long-menu scrolling, wraparound, partial redraw and submenu restoration");
}
