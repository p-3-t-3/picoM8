// In-memory settings for host tests and the host emulator (no SD card).
#include "../../src/platform/settings.h"

#include <stdio.h>
#include <string.h>

#define STUB_SETTINGS 16

static struct { char key[32]; char value[96]; } stub_settings[STUB_SETTINGS];

int picom8_setting_get(const char *key, char *value, size_t size) {
    if (size) value[0] = 0;
    for (int i = 0; i < STUB_SETTINGS; ++i)
        if (stub_settings[i].key[0] && !strcmp(stub_settings[i].key, key)) {
            if (size) snprintf(value, size, "%s", stub_settings[i].value);
            return 1;
        }
    return 0;
}

void picom8_setting_set(const char *key, const char *value) {
    int slot = -1;
    for (int i = 0; i < STUB_SETTINGS; ++i) {
        if (!strcmp(stub_settings[i].key, key)) { slot = i; break; }
        if (slot < 0 && !stub_settings[i].key[0]) slot = i;
    }
    if (slot < 0) return;
    snprintf(stub_settings[slot].key, sizeof stub_settings[slot].key, "%s", key);
    snprintf(stub_settings[slot].value, sizeof stub_settings[slot].value, "%s",
             value ? value : "");
}
