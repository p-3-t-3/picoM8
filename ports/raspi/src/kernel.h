// raspiM8 kernel: Circle devices and the core split.
#ifndef RASPIM8_KERNEL_H
#define RASPIM8_KERNEL_H

#include <circle/actled.h>
#include <circle/bcmframebuffer.h>
#include <circle/devicenameservice.h>
#include <circle/exceptionhandler.h>
#include <circle/interrupt.h>
#include <circle/koptions.h>
#include <circle/logger.h>
#include <circle/memory.h>
#include <circle/multicore.h>
#include <circle/serial.h>
#include <circle/timer.h>
#include <circle/types.h>
#include <circle/usb/usbhcidevice.h>
#include <SDCard/emmc.h>

#include "circle_audio.h"

enum TShutdownMode {
    ShutdownNone,
    ShutdownHalt,
    ShutdownReboot
};

// Cores 1 and 2 (see kernel.cpp for what runs where).
class CRaspiM8Cores : public CMultiCoreSupport {
public:
    explicit CRaspiM8Cores(CMemorySystem *memory) : CMultiCoreSupport(memory) {}
    void Run(unsigned core) override;
};

class CKernel {
public:
    CKernel(void);

    boolean Initialize(void);
    TShutdownMode Run(void);

private:
    // do not change this order
    CActLED m_ActLED;
    CKernelOptions m_Options;
    CDeviceNameService m_DeviceNameService;
    CSerialDevice m_Serial;
    CExceptionHandler m_ExceptionHandler;
    CInterruptSystem m_Interrupt;
    CTimer m_Timer;
    CLogger m_Logger;
    CUSBHCIDevice m_USBHCI;
    CEMMCDevice m_EMMC;
    CBcmFrameBuffer m_FrameBuffer;
    CRaspiM8Sound m_Sound;
    CRaspiM8Cores m_Cores;
};

#endif
