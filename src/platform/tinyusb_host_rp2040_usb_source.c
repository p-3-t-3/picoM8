#if defined(PICOM8_ENABLE_USB_HOST) && PICOM8_ENABLE_USB_HOST && \
    (!defined(PICOM8_KEYBOARD_PIO_USB) || !PICOM8_KEYBOARD_PIO_USB || PICOM8_KEYBOARD_AUTO_USB)
#include "portable/raspberrypi/rp2040/rp2040_usb.c"
#endif
