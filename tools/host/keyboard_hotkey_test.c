#include "../../src/platform/hid_keys.h"
#include "../../src/platform/usb_keyboard_input.h"
#include "../../src/machines/ondra/ondra.h"
#include "../../src/machines/msx1/msx1.h"
#include "../../src/machines/sordm5/sordm5.h"
#include "../../src/machines/pmd85/pmd85.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

// Ondra delivers its matrix to the bus instead of exposing a row getter.
static uint8_t ondra_rows[10];
void ondra_set_key_matrix(const uint8_t rows[10]) { memcpy(ondra_rows, rows, 10); }
extern void ondra_keyboard_update(void);

typedef struct {
    uint8_t ondra[10], msx[MSX1_KEY_ROWS], sord[SORDM5_KEY_ROWS], pmd[16];
    uint8_t joystick;
} matrices_t;

static void matrices(matrices_t *out) {
    memset(out, 0, sizeof *out);
    ondra_keyboard_update();
    msx1_keyboard_update();
    sordm5_keyboard_update();
    pmd85_keyboard_update();
    memcpy(out->ondra, ondra_rows, sizeof out->ondra);
    for (unsigned i = 0; i < sizeof out->msx; ++i) out->msx[i] = msx1_keyboard_row(i);
    for (unsigned i = 0; i < sizeof out->sord; ++i) out->sord[i] = sordm5_keyboard_row(i);
    for (unsigned i = 0; i < sizeof out->pmd; ++i) out->pmd[i] = pmd85_keyboard_read_b(i);
    out->joystick = sordm5_joystick();
}

static void report(uint8_t mods, uint8_t first, uint8_t second) {
    uint8_t keys[6] = { first, second, 0, 0, 0, 0 };
    usb_keyboard_input_set_report(mods, keys);
}

int main(void) {
    assert(PICOM8_HOTKEY_MENU == 0x47);
    usb_keyboard_input_init();
    matrices_t empty, normal, with_menu;
    matrices(&empty);
    assert(!usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU));
    report(0, HID_SCROLL_LOCK, 0);
    assert(usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU));
    assert(usb_keyboard_input_usage_held(HID_SCROLL_LOCK)); // Raw input remains available to menu.
    matrices(&with_menu);
    assert(!memcmp(&empty, &with_menu, sizeof empty));
    // The dedicated key is consumed while held regardless of modifier order.
    for (unsigned mods = 0; mods < 256; ++mods) {
        uint8_t guest_mods, guest_keys[6];
        report((uint8_t)mods, HID_SCROLL_LOCK, 0x04); // A remains a normal machine key.
        assert(usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU));
        usb_keyboard_input_get_machine_report(&guest_mods, guest_keys);
        assert(guest_mods == mods && guest_keys[0] == 0 && guest_keys[1] == 0x04);
        matrices(&with_menu);
        report((uint8_t)mods, 0, 0x04);
        matrices(&normal);
        assert(!memcmp(&normal, &with_menu, sizeof normal));
    }
    // Ctrl and Esc, alone or together, remain machine input.
    report(HID_MOD_LCTRL, HID_ESC, 0);
    assert(!usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU));
    assert(!usb_keyboard_input_hotkey_held(HID_ESC));
    msx1_keyboard_update();
    assert(!(msx1_keyboard_row(6) & (1u << 1)));
    assert(!(msx1_keyboard_row(7) & (1u << 2)));
    report(0, HID_ESC, 0);
    msx1_keyboard_update();
    assert(msx1_keyboard_row(6) & (1u << 1));
    assert(!(msx1_keyboard_row(7) & (1u << 2)));
    report(HID_MOD_RCTRL, 0, 0);
    msx1_keyboard_update();
    assert(!(msx1_keyboard_row(6) & (1u << 1)));
    assert(msx1_keyboard_row(7) & (1u << 2));
    // Both established MSX STOP mappings remain available.
    const uint8_t stop_keys[] = { 0x46, 0x48 }; // Print Screen, Pause/Break.
    for (unsigned i = 0; i < sizeof stop_keys; ++i) {
        report(0, stop_keys[i], 0);
        assert(!usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU));
        msx1_keyboard_update();
        assert(!(msx1_keyboard_row(7) & (1u << 4)));
    }
    // PMD uses every function key: none is lost to the new menu binding.
    for (unsigned fn = 0; fn < 12; ++fn) {
        report(0, (uint8_t)(0x3A + fn), 0);
        assert(!usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU));
        pmd85_keyboard_update();
        assert(!(pmd85_keyboard_read_b(fn) & 1u));
    }
    // Ctrl with function keys remains machine input.
    const uint8_t ctrl_keys[] = { HID_F8, HID_F7 };
    for (unsigned i = 0; i < sizeof ctrl_keys; ++i) {
        report(0, ctrl_keys[i], 0);
        assert(!usb_keyboard_input_hotkey_held(ctrl_keys[i]));
        report(HID_MOD_LCTRL | HID_MOD_RCTRL, ctrl_keys[i], 0);
        assert(!usb_keyboard_input_hotkey_held(ctrl_keys[i]));
        uint8_t mods, keys[6];
        usb_keyboard_input_get_machine_report(&mods, keys);
        assert(mods == (HID_MOD_LCTRL | HID_MOD_RCTRL) && keys[0] == ctrl_keys[i]);
        msx1_keyboard_update();
        assert(!(msx1_keyboard_row(6) & (1u << 1)));
        pmd85_keyboard_update();
        assert(!(pmd85_keyboard_read_b(ctrl_keys[i] - 0x3A) & 1u));
    }
    // Held reports stay consumed; releasing and pressing works as a new press.
    for (unsigned i = 0; i < 3; ++i) {
        report(0, HID_SCROLL_LOCK, 0);
        assert(usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU));
        matrices(&with_menu);
        assert(!memcmp(&empty, &with_menu, sizeof empty));
    }
    usb_keyboard_input_clear_report();
    assert(!usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU));
    matrices(&normal);
    assert(!memcmp(&empty, &normal, sizeof empty));
    report(0, HID_SCROLL_LOCK, 0);
    assert(usb_keyboard_input_hotkey_held(PICOM8_HOTKEY_MENU));
    puts("PASS: Scroll Lock consumed; Ctrl+F7/F8, MSX Ctrl/Esc/STOP and PMD F1-F12 passed through");
}
