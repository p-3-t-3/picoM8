// SdFat has references to Serial in an unused backend. USB device support is
// disabled because the Pico runs as USB host, so provide only the symbol.
#if defined(PIO_FRAMEWORK_ARDUINO_NO_USB)
extern "C" unsigned char Serial[64] __attribute__((aligned(4)));
unsigned char Serial[64] __attribute__((aligned(4)));
#endif
