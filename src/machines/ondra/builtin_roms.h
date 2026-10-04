#ifndef BUILTIN_ROMS_H
#define BUILTIN_ROMS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const char *name;
    const uint8_t *socket_a;
    int socket_a_len;
    const uint8_t *socket_b;
    int socket_b_len;
    uint8_t from_sd;
} ondra_rom_profile_t;

void ondra_rom_profiles_init(void);
int ondra_rom_profile_count(void);
int ondra_rom_default_profile(void);
const ondra_rom_profile_t *ondra_rom_profile_get(int index);
int ondra_rom_profile_prepare(int index);
const char *ondra_rom_profile_last_error(void);

#ifdef __cplusplus
}
#endif

#endif
