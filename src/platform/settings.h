// =====================================================================
// settings.h — remembered choices that survive a reboot or power cycle.
// ---------------------------------------------------------------------
// One small key=value text file on the SD card (/picom8/settings.cfg).
// Keys are "machine" or "<machine>.<choice>", values are SD paths or
// short names ("" = built-in). Core 1 only: menu and prepare().
// Without a card nothing is remembered and every get() misses.
// =====================================================================
#ifndef PICOM8_SETTINGS_H
#define PICOM8_SETTINGS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// 1 and the stored value when the key exists, otherwise 0 and "".
int picom8_setting_get(const char *key, char *value, size_t size);

// Stores the value; the card is written only when it changes.
void picom8_setting_set(const char *key, const char *value);

#ifdef __cplusplus
}
#endif
#endif
