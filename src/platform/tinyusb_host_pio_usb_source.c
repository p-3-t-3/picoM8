#if defined(PICOM8_ENABLE_USB_HOST) && PICOM8_ENABLE_USB_HOST && \
    defined(PICOM8_KEYBOARD_PIO_USB) && PICOM8_KEYBOARD_PIO_USB
#if PICOM8_KEYBOARD_AUTO_USB
#define PICOM8_HCD_PREFIX picom8_pio_
#include "tinyusb_hcd_rename.h"
#endif
#include "portable/raspberrypi/pio_usb/hcd_pio_usb.c"
#if PICOM8_KEYBOARD_AUTO_USB
extern void picom8_pio_usb_host_deinit(void);
bool hcd_deinit(uint8_t rhport) {
    (void)rhport;
    picom8_pio_usb_host_deinit();
    return true;
}
#endif
#endif
