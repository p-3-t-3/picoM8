// USB keyboard behind picoM8's usb_keyboard_host.h (see circle_usb.cpp).
#ifndef RASPIM8_CIRCLE_USB_H
#define RASPIM8_CIRCLE_USB_H

#include <circle/usb/usbhcidevice.h>

// The host controller is owned by CKernel and must be initialised in
// plug-and-play mode before the first usb_keyboard_host_task().
void raspim8_usb_attach(CUSBHCIDevice *hci);

#endif
