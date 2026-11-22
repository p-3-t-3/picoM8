#ifndef BIN_FILES_H
#define BIN_FILES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int ondra_bin_file_load(const char *path);
int ondra_bin_file_last_started(void);
uint16_t ondra_bin_file_last_start(void);
int ondra_bin_file_last_blocks(void);
const char *ondra_bin_file_last_error(void);

#ifdef __cplusplus
}
#endif

#endif
