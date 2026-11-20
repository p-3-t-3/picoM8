#if !PICOM8_KEYBOARD_MATRIX
#define PICOM8_HCD_PREFIX picom8_pio_
#include "tinyusb_hcd_rename.h"
#include "portable/raspberrypi/pio_usb/hcd_pio_usb.c"
extern void picom8_pio_usb_host_deinit(void);
bool hcd_deinit(uint8_t rhport) {
    (void)rhport;
    picom8_pio_usb_host_deinit();
    return true;
}
#endif
