// z80ctc.c — věrný přepis Z80CTC.js do C.
#include "z80ctc.h"
#include "../core/hot_sections.h"

// --- pomocníci konzistentní s počítadly (jediné mutátory count) ---
static void PICOM8_HOT_FUNC(raise_int)(z80ctc_t *c, ctc_channel_t *ch) {
    if (!ch->interruptPending) { ch->interruptPending = 1; c->pendingCount++; }
}
static void PICOM8_HOT_FUNC(clear_pending)(z80ctc_t *c, ctc_channel_t *ch) {
    if (ch->interruptPending) { ch->interruptPending = 0; c->pendingCount--; }
}
static void PICOM8_HOT_FUNC(enter_service)(z80ctc_t *c, ctc_channel_t *ch) {
    if (!ch->interruptUnderService) { ch->interruptUnderService = 1; c->underServiceCount++; }
}
static void PICOM8_HOT_FUNC(clear_service)(z80ctc_t *c, ctc_channel_t *ch) {
    if (ch->interruptUnderService) { ch->interruptUnderService = 0; c->underServiceCount--; }
}

static void PICOM8_HOT_FUNC(channel_reset)(ctc_channel_t *ch) {
    ch->interruptEnabled = 0; ch->counterMode = 0; ch->prescaler = 16;
    ch->risingEdge = 0; ch->externalTrigger = 0; ch->waitingForConstant = 0;
    ch->timeConstant = 0; ch->periodCycles = 0; ch->remainingCycles = 0;
    ch->running = 0; ch->interruptPending = 0; ch->interruptUnderService = 0;
}

void PICOM8_HOT_FUNC(ctc_reset)(z80ctc_t *c) {
    c->vectorBase = 0; c->pendingCount = 0; c->underServiceCount = 0;
    for (int i = 0; i < 4; i++) channel_reset(&c->ch[i]);
}

static void PICOM8_HOT_FUNC(channel_write_control)(z80ctc_t *c, ctc_channel_t *ch, uint8_t value) {
    ch->interruptEnabled   = (value & 0x80) != 0;
    ch->counterMode        = (value & 0x40) != 0;
    ch->prescaler          = (value & 0x20) != 0 ? 256 : 16;
    ch->risingEdge         = (value & 0x10) != 0;
    ch->externalTrigger    = (value & 0x08) != 0;
    ch->waitingForConstant = (value & 0x04) != 0;
    if ((value & 0x02) != 0) {          // software reset
        ch->running = 0;
        ch->remainingCycles = 0;
        clear_pending(c, ch);
        clear_service(c, ch);
    }
}

static void PICOM8_HOT_FUNC(channel_write_constant)(ctc_channel_t *ch, uint8_t value) {
    ch->timeConstant = (value & 0xFF) ? (value & 0xFF) : 256;
    ch->waitingForConstant = 0;
    if (ch->counterMode) {
        ch->periodCycles = ch->timeConstant;
        ch->remainingCycles = ch->timeConstant;
        ch->running = 1;
        return;
    }
    ch->periodCycles = ch->prescaler * ch->timeConstant;
    ch->remainingCycles = ch->periodCycles;
    ch->running = !ch->externalTrigger;
}

static void PICOM8_HOT_FUNC(channel_tick)(z80ctc_t *c, ctc_channel_t *ch, int cycles) {
    if (!ch->running || ch->counterMode || ch->periodCycles <= 0) return;
    ch->remainingCycles -= cycles;
    while (ch->remainingCycles <= 0) {
        ch->remainingCycles += ch->periodCycles;
        if (ch->interruptEnabled) raise_int(c, ch);
    }
}

static void PICOM8_HOT_FUNC(channel_trigger)(z80ctc_t *c, ctc_channel_t *ch) {
    if (ch->counterMode) {
        if (ch->timeConstant <= 0 || !ch->running) return;
        if (ch->remainingCycles <= 0) ch->remainingCycles = ch->periodCycles;
        if (--ch->remainingCycles <= 0) {
            ch->remainingCycles = ch->periodCycles;
            if (ch->interruptEnabled) raise_int(c, ch);
        }
        return;
    }
    if (ch->externalTrigger && !ch->running && ch->periodCycles > 0) {
        ch->running = 1;
        ch->remainingCycles = ch->periodCycles;
    }
}

void PICOM8_HOT_FUNC(ctc_write)(z80ctc_t *c, int channelIndex, uint8_t value) {
    ctc_channel_t *ch = &c->ch[channelIndex & 3];
    if (ch->waitingForConstant) { channel_write_constant(ch, value); return; }
    if ((value & 0x01) == 0) {
        if ((channelIndex & 3) == 0) c->vectorBase = value & 0xF8;
        return;
    }
    channel_write_control(c, ch, value);
}

uint8_t PICOM8_HOT_FUNC(ctc_read)(z80ctc_t *c, int channelIndex) {
    ctc_channel_t *ch = &c->ch[channelIndex & 3];
    if (ch->periodCycles <= 0) return 0;
    if (ch->counterMode) return ch->remainingCycles & 0xFF;
    if (!ch->running) return 0;
    int v = (ch->remainingCycles + ch->prescaler - 1) / ch->prescaler;  // ceil
    if (v < 1) v = 1;
    return v & 0xFF;
}

void PICOM8_HOT_FUNC(ctc_tick)(z80ctc_t *c, int cycles) {
    for (int i = 0; i < 4; i++) channel_tick(c, &c->ch[i], cycles);
}

void PICOM8_HOT_FUNC(ctc_trigger)(z80ctc_t *c, int channelIndex) {
    channel_trigger(c, &c->ch[channelIndex & 3]);
}

int PICOM8_HOT_FUNC(ctc_any_under_service)(z80ctc_t *c) {
    return c->underServiceCount > 0;
}

ctc_pending_t PICOM8_HOT_FUNC(ctc_get_pending)(z80ctc_t *c) {
    ctc_pending_t r = { 0, 0, 0 };
    if (c->pendingCount == 0) return r;
    int top = 4;
    if (c->underServiceCount > 0) {
        for (int i = 0; i < 4; i++)
            if (c->ch[i].interruptUnderService) { top = i; break; }
    }
    for (int i = 0; i < top; i++) {
        if (c->ch[i].interruptPending) {
            r.channel = i;
            r.vector = (c->vectorBase & 0xF8) | ((i & 3) << 1);
            r.valid = 1;
            return r;
        }
    }
    return r;
}

void PICOM8_HOT_FUNC(ctc_acknowledge)(z80ctc_t *c, int channelIndex) {
    ctc_channel_t *ch = &c->ch[channelIndex & 3];
    clear_pending(c, ch);
    enter_service(c, ch);
}

void PICOM8_HOT_FUNC(ctc_return_from_interrupt)(z80ctc_t *c) {
    if (c->underServiceCount == 0) return;
    for (int i = 0; i < 4; i++)
        if (c->ch[i].interruptUnderService) { clear_service(c, &c->ch[i]); return; }
}
