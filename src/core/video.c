#include "video.h"

#include <stdlib.h>
#include <string.h>

// Dva buffery. Producent (Core 0) kopíruje do toho, který zrovna nečte
// konzument (Core 1); hotový snímek pak označí jako `ready`.
//
// Vlastnictví bufferů si obě jádra předávají přes tři indexy a ty se mění
// pod zámkem. Zamyká se jen ta výměna indexů, ne kopírování ani kreslení —
// jde o pár instrukcí padesátkrát za sekundu, což je proti obsahu snímku
// neměřitelné. Bez zámku by šlo trefit okno, ve kterém si producent vybere
// buffer zrovna v okamžiku, kdy si ho konzument bere, a kreslilo by se
// z rozepsaných dat.
static const video_source_t *src;

static unsigned overlay_first[2], overlay_height[2];
static void (*overlay_compose)(unsigned y, uint8_t *row, unsigned width);

void video_set_row_overlays(unsigned first, unsigned height,
                            unsigned first2, unsigned height2,
                            void (*compose)(unsigned y, uint8_t *row, unsigned width)) {
    overlay_first[0] = first;
    overlay_height[0] = height;
    overlay_first[1] = first2;
    overlay_height[1] = height2;
    overlay_compose = compose;
}

void video_set_row_overlay(unsigned first, unsigned height,
                           void (*compose)(unsigned y, uint8_t *row, unsigned width)) {
    video_set_row_overlays(first, height, 0, 0, compose);
}

uint8_t *video_row_begin(unsigned y, uint8_t *dst, uint8_t *scratch) {
    if (!overlay_compose) return dst;
    for (unsigned band = 0; band < 2; ++band)
        if (y >= overlay_first[band] && y - overlay_first[band] < overlay_height[band])
            return scratch;
    return dst;
}

void video_row_end(unsigned y, uint8_t *dst, uint8_t *row, unsigned width) {
    if (row == dst) return;
    if (overlay_compose) overlay_compose(y, row, width);
    memcpy(dst, row, width);
}

uint8_t video_border_color(void) {
    return src && src->border_color ? src->border_color() : 0;
}

static int wide_supported;

void video_set_wide_supported(int supported) { wide_supported = supported != 0; }
int video_wide_supported(void) { return wide_supported; }

video_wide_line_fn video_wide_line(void) {
    return wide_supported && src && src->wide && src->wide_line && src->wide()
        ? src->wide_line : NULL;
}

static uint8_t *slot[2];
static int slot_count = 2;
static volatile int ready_slot = -1;   // hotový, nevyzvednutý snímek
static volatile int read_slot = -1;    // z tohohle právě kreslí Core 1
static volatile uint32_t dropped;

static void (*lock_enter)(void);
static void (*lock_exit)(void);

void video_set_lock(void (*enter)(void), void (*exit_)(void)) {
    lock_enter = enter;
    lock_exit = exit_;
}

static inline void lock(void) { if (lock_enter) lock_enter(); }
static inline void unlock(void) { if (lock_exit) lock_exit(); }

int video_init(const video_source_t *source) {
    if (!source || !source->capture || !source->render || !source->snapshot_size)
        return 0;

    src = source;
    ready_slot = -1;
    read_slot = -1;
    dropped = 0;
    video_set_row_overlay(0, 0, NULL);
    slot_count = (source->snapshot_slots == 1) ? 1 : 2;

    for (int i = 0; i < 2; ++i) {
        free(slot[i]);
        slot[i] = NULL;
    }
    for (int i = 0; i < slot_count; ++i) {
        slot[i] = (uint8_t *)malloc(source->snapshot_size);
        if (!slot[i]) {
            // Bez bufferu se nesmí publikovat: video_publish() by kopírovalo
            // do NULL a Core 0 by spadl. Stroj poběží, jen bez obrazu.
            for (int j = 0; j < i; ++j) {
                free(slot[j]);
                slot[j] = NULL;
            }
            src = NULL;
            return 0;
        }
        memset(slot[i], 0, source->snapshot_size);
    }
    return 1;
}

void video_release(void) {
    src = NULL;
    ready_slot = -1;
    read_slot = -1;
    for (int i = 0; i < 2; ++i) {
        free(slot[i]);
        slot[i] = NULL;
    }
}

void video_publish(void) {
    if (!src) return;

    lock();
    int target = (read_slot == 0) ? 1 : 0;
    // S jediným bufferem se snímek zahodí, dokud z něj Core 1 kreslí.
    if (slot_count == 1 && read_slot == 0) target = -1;
    int stale = ready_slot;
    if (target >= 0) ready_slot = -1;  // rozepsaný buffer nikdo nesmí vzít
    unlock();

    if (target < 0) {
        ++dropped;
        return;
    }

    // Předchozí snímek si Core 1 nestihlo vyzvednout. Emulace kvůli
    // vykreslování nikdy nečeká, takže ho jen započítáme a přepíšeme.
    if (stale >= 0) ++dropped;

    src->capture(slot[target]);

    lock();
    ready_slot = target;
    unlock();
}

int video_consume(uint8_t *fb, unsigned pitch) {
    if (!src || !fb) return 0;

    lock();
    int index = ready_slot;
    if (index >= 0) {
        read_slot = index;            // od téhle chvíle se do něj nepíše
        ready_slot = -1;
    }
    unlock();

    if (index < 0) return 0;

    src->render(slot[index], fb, pitch);

    lock();
    read_slot = -1;
    unlock();
    return 1;
}

uint32_t video_dropped_frames(void) { return dropped; }
