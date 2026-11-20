#ifndef PICOM8_CPU_OVERLAY_H
#define PICOM8_CPU_OVERLAY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Copy the SRAM code of the CPU named like machine_iface_t.cpu_name ("Z80",
// "i8080") and move the heap limit to its start. Call on the menu core
// before the machine allocates or runs anything. Returns 0 when the heap has
// already grown into that CPU's SRAM; then only a reboot can load it.
int picom8_cpu_overlay_load(const char *cpu_name);

// Size of the whole heap region under the current limit (diagnostics).
uint32_t picom8_cpu_overlay_heap_bytes(void);

#ifdef __cplusplus
}
#endif

#endif
