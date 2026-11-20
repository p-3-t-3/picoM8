#if !PICOM8_KEYBOARD_MATRIX
#include "tusb_option.h"
#undef CFG_TUH_RPI_PIO_USB
#define CFG_TUH_RPI_PIO_USB 0
#define PICOM8_HCD_PREFIX picom8_native_
#include "tinyusb_hcd_rename.h"
#include "portable/raspberrypi/rp2040/hcd_rp2040.c"
#endif
