#ifndef SETTINGS_STORE_H
#define SETTINGS_STORE_H

#include <stdint.h>

typedef struct {
    uint16_t target_time_sec;
    uint8_t speed_percent;
    uint8_t auto_reverse_enabled;
    uint16_t auto_reverse_interval_sec;
} PersistedSettings;

void settings_store_load(PersistedSettings *settings);
uint8_t settings_store_save(const PersistedSettings *settings);

#endif
