// usb_keyboard_host.h on the Pi: Circle's USB stack instead of TinyUSB.
//
// Circle delivers the keyboard's boot report (modifier byte + six key
// codes) to a raw status handler, which is exactly the report picoM8's
// usb_keyboard_input.c expects, so the machines' HID-to-matrix tables are
// reused as they are.
//
// usb_keyboard_host_task() keeps its picoM8 role: menus and long SD reads
// call it to keep the keyboard alive. Circle's plug-and-play update must
// run on Core 0 only, so calls from the emulation core (tape reads) are
// ignored; Core 0 pumps it continuously anyway.
#include "circle_usb.h"

extern "C" {
#include "usb_keyboard_host.h"
#include "usb_keyboard_input.h"
}

#include <circle/devicenameservice.h>
#include <circle/multicore.h>
#include <circle/timer.h>
#include <circle/usb/usbkeyboard.h>
#include <circle/util.h>

static CUSBHCIDevice *usb_hci;
static CUSBKeyboardDevice *volatile keyboard;
static usb_keyboard_host_status_t status;

static void key_status_raw(unsigned char modifiers, const unsigned char keys[6]) {
    usb_keyboard_input_set_report(modifiers, keys);
    ++status.report_count;
    status.last_report_ms = CTimer::GetClockTicks() / 1000u;
}

static void keyboard_removed(CDevice *device, void *context) {
    (void)device;
    (void)context;
    keyboard = nullptr;
    status.hid_mounted = 0;
    ++status.umount_count;
    usb_keyboard_input_clear_report();
}

void raspim8_usb_attach(CUSBHCIDevice *hci) { usb_hci = hci; }

void usb_keyboard_host_init(void) { status.host_started = usb_hci != nullptr; }

void usb_keyboard_host_task(void) {
    if (!usb_hci || CMultiCoreSupport::ThisCore() != 0) return;
    ++status.task_count;

    if (!usb_hci->UpdatePlugAndPlay() && keyboard) return;

    if (!keyboard) {
        CUSBKeyboardDevice *kbd = static_cast<CUSBKeyboardDevice *>(
            CDeviceNameService::Get()->GetDevice("ukbd1", FALSE));
        if (kbd) {
            kbd->RegisterRemovedHandler(keyboard_removed);
            kbd->RegisterKeyStatusHandlerRaw(key_status_raw);
            keyboard = kbd;
            status.hid_mounted = 1;
            ++status.mount_count;
        }
    }
}

void usb_keyboard_host_get_status(usb_keyboard_host_status_t *out) {
    if (out) *out = status;
}
