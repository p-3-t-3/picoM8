#ifndef PICOM8_ONDRA_SNAPSHOT_H
#define PICOM8_ONDRA_SNAPSHOT_H

#include <stddef.h>
#include <stdint.h>
#include "../../cpu/z80/z80.h"
#include "../../devices/sn76489.h"
#include "ondra.h"
#include "../../core/esnap.h"

#define ONDRA_SNAPSHOT_DIR "/ondra/esnaps"

#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    z80_snapshot_state_t cpu;
    ondra_bus_state_t bus;
    sn76489_snapshot_t psg;
    uint64_t master_tstates, total_frames;
    int has_psg, paused;
} ondra_snapshot_state_t;

/* Component schema 1 payloads; RAM/ROM are streamed separately. */
int ondra_esnap_decode(const char type[4], const uint8_t *data, size_t len,
                       ondra_snapshot_state_t *state);
size_t ondra_esnap_encode(const char type[4], uint8_t *data,
                          const ondra_snapshot_state_t *state);
int ondra_snapshot_load(const char *path);
int ondra_snapshot_save(const char *path);
int ondra_snapshot_save_new(char *path, size_t size);
const char *ondra_snapshot_error(void);
int ondra_snapshot_paused(void);
void ondra_snapshot_get_time(uint64_t *tstates, uint64_t *frames);
void ondra_snapshot_set_time(uint64_t tstates, uint64_t frames);
#ifdef __cplusplus
}
#endif
#endif
