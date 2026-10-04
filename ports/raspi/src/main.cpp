// Circle entry point, as in Circle's samples.
#include "kernel.h"

#include <circle/startup.h>

int main(void) {
    // Cannot return here because some destructors used in CKernel are
    // not implemented.
    CKernel kernel;
    if (!kernel.Initialize()) {
        halt();
        return EXIT_HALT;
    }

    switch (kernel.Run()) {
    case ShutdownReboot:
        reboot();
        return EXIT_REBOOT;

    case ShutdownHalt:
    default:
        halt();
        return EXIT_HALT;
    }
}
