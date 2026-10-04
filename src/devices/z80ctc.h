// z80ctc.h — Z80 CTC jako sdílená periferie picoM8 (port Z80CTC.js).
// Používá ho SORD M5, kde je VDP INT drátovaný na
// kanál 3.
// Čtyři kanály na portech $00-$03, IM2 vektory, daisy-chain s IUS a
// RETI handshake. VDP INT je drátovaný na CTC kanál 3 (CK3=VDP INT).
#ifndef PICOM8_Z80CTC_H
#define PICOM8_Z80CTC_H

#include <stdint.h>

typedef struct {
    int interruptEnabled;
    int counterMode;
    int prescaler;          // 16 nebo 256
    int risingEdge;
    int externalTrigger;
    int waitingForConstant;
    int timeConstant;
    int periodCycles;
    int remainingCycles;
    int running;
    int interruptPending;
    int interruptUnderService;
} ctc_channel_t;

typedef struct {
    ctc_channel_t ch[4];
    int vectorBase;
    int pendingCount;
    int underServiceCount;
} z80ctc_t;

typedef struct { int channel; int vector; int valid; } ctc_pending_t;

void    ctc_reset(z80ctc_t *c);
void    ctc_write(z80ctc_t *c, int channelIndex, uint8_t value);
uint8_t ctc_read(z80ctc_t *c, int channelIndex);
void    ctc_tick(z80ctc_t *c, int cycles);
void    ctc_trigger(z80ctc_t *c, int channelIndex);
int     ctc_any_under_service(z80ctc_t *c);
ctc_pending_t ctc_get_pending(z80ctc_t *c);
void    ctc_acknowledge(z80ctc_t *c, int channelIndex);
void    ctc_return_from_interrupt(z80ctc_t *c);

#endif
