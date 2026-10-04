#if defined(PICOM8_ENABLE_USB_HOST) && PICOM8_ENABLE_USB_HOST && \
    (!defined(PICOM8_KEYBOARD_PIO_USB) || !PICOM8_KEYBOARD_PIO_USB)
#include "portable/raspberrypi/rp2040/hcd_rp2040.c"
#endif
