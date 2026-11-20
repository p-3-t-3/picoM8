// cpu_overlay.c - load the selected CPU's SRAM code; give the rest to the heap.
//
// scripts/picom8_cpu_overlay.ld end-aligns the Z80 and 8080 overlays at the
// top of SRAM. Until a machine is chosen, the heap stops below the lower of
// the two. Loading one CPU copies it from flash and raises the heap limit to
// that CPU's start, so the other CPU's reservation becomes ordinary heap.
#include "cpu_overlay.h"

#include <malloc.h>
#include <reent.h>
#include <stdint.h>
#include <string.h>

extern char end;
extern char __picom8_z80_start[], __picom8_z80_end[], __picom8_z80_load[];
extern char __picom8_i8080_start[], __picom8_i8080_end[], __picom8_i8080_load[];
extern void __malloc_lock(struct _reent *);
extern void __malloc_unlock(struct _reent *);

static char *heap_end;
static char *heap_limit;

static char *lowest_overlay(void) {
    return __picom8_z80_start < __picom8_i8080_start
         ? __picom8_z80_start : __picom8_i8080_start;
}

// Replaces the framework's weak _sbrk. malloc calls it with its lock held.
void *_sbrk(int incr) {
    if (!heap_end) heap_end = &end;
    if (!heap_limit) heap_limit = lowest_overlay();
    char *prev = heap_end;
    if (incr > 0 && (uintptr_t)incr > (uintptr_t)(heap_limit - heap_end))
        return (void *)-1;
    heap_end += incr;
    return prev;
}

int picom8_cpu_overlay_load(const char *cpu_name) {
    char *start = lowest_overlay();
    const char *load = NULL;
    size_t size = 0;
    if (cpu_name && !strcmp(cpu_name, "Z80")) {
        start = __picom8_z80_start;
        load = __picom8_z80_load;
        size = (size_t)(__picom8_z80_end - __picom8_z80_start);
    } else if (cpu_name && !strcmp(cpu_name, "i8080")) {
        start = __picom8_i8080_start;
        load = __picom8_i8080_load;
        size = (size_t)(__picom8_i8080_end - __picom8_i8080_start);
    }

    // A machine left with Esc has freed its memory; return the free top of
    // the heap so the other CPU's code fits without a reboot.
    malloc_trim(0);
    __malloc_lock(_REENT);
    if (!heap_end) heap_end = &end;
    // Memory still allocated inside this CPU's code area: only a reboot
    // can load it.
    if (heap_end > start) {
        __malloc_unlock(_REENT);
        return 0;
    }
    heap_limit = start;
    if (size) memcpy(start, load, size);
    __asm volatile("dsb\n\tisb" ::: "memory");
    __malloc_unlock(_REENT);
    return 1;
}

uint32_t picom8_cpu_overlay_heap_bytes(void) {
    char *limit = heap_limit ? heap_limit : lowest_overlay();
    return (uint32_t)(limit - &end);
}
