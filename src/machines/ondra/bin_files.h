#ifndef BIN_FILES_H
#define BIN_FILES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void ondra_bin_files_init(void);
int ondra_bin_file_count(void);
const char *ondra_bin_file_name(int index);
const char *ondra_bin_file_path(int index);
uint32_t ondra_bin_file_size(int index);
int ondra_bin_file_load(const char *path);
void ondra_bin_files_release(void);
int ondra_bin_file_last_started(void);
uint16_t ondra_bin_file_last_start(void);
int ondra_bin_file_last_blocks(void);
const char *ondra_bin_file_last_error(void);

#ifdef __cplusplus
}
#endif

#endif
