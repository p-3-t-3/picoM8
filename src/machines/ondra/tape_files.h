#ifndef TAPE_FILES_H
#define TAPE_FILES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ONDRA_TAPE_STOPPED = 0,
    ONDRA_TAPE_ARMED,
    ONDRA_TAPE_PLAYING,
    ONDRA_TAPE_FINISHED,
    ONDRA_TAPE_ERROR,
    ONDRA_TAPE_RECORDING
} ondra_tape_state_t;

void ondra_tape_files_init(void);
void ondra_tape_files_release(void);
int ondra_tape_file_count(void);
const char *ondra_tape_file_name(int index);
const char *ondra_tape_file_path(int index);
uint32_t ondra_tape_file_size(int index);
int ondra_tape_file_validate(int index);
int ondra_tape_file_play(int index);
void ondra_tape_file_stop(void);
int ondra_tape_file_is_playing(void);
ondra_tape_state_t ondra_tape_file_state(void);
int ondra_tape_file_progress_percent(void);
void ondra_tape_motor_set(uint8_t on);
void ondra_tape_advance(uint32_t tstates);
int ondra_tape_file_last_blocks(void);
uint32_t ondra_tape_file_last_data_bytes(void);
const char *ondra_tape_file_last_error(void);
const char *ondra_tape_state_label(ondra_tape_state_t state);

#ifdef __cplusplus
}
#endif

#endif
