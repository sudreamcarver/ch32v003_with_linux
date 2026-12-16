#include "settings_store.h"

#include "ch32v00x_conf.h"

#define SETTINGS_FLASH_PAGE_ADDRESS 0x08003FC0u
#define SETTINGS_MAGIC 0x5346u
#define SETTINGS_VERSION 0x0002u
#define SETTINGS_MIN_TIME_SEC 10u
#define SETTINGS_MAX_TIME_SEC 3599u
#define SETTINGS_MAX_SPEED_PERCENT 100u
#define SETTINGS_FLASH_TIMEOUT 0x0000FFFFu

typedef struct
{
    uint16_t magic;
    uint16_t version;
    uint16_t target_time_sec;
    uint16_t speed_percent;
    uint16_t checksum;
    uint16_t auto_reverse_enabled;
    uint16_t auto_reverse_interval_sec;
} SettingsFlashRecord;

static uint16_t
settings_record_checksum (const SettingsFlashRecord *record)
{
    return (uint16_t)(record->magic ^ record->version ^ record->target_time_sec
                      ^ record->speed_percent ^ 0x5AA5u
                      ^ (record->version == 2u ? record->auto_reverse_enabled
                         ^ record->auto_reverse_interval_sec : 0u));
}

static uint8_t
settings_record_valid (const SettingsFlashRecord *record)
{
    if (record->magic != SETTINGS_MAGIC)
        {
            return 0u;
        }
    if (record->version != 1u && record->version != SETTINGS_VERSION)
        {
            return 0u;
        }
    if (record->checksum != settings_record_checksum (record))
        {
            return 0u;
        }
    if ((record->target_time_sec < SETTINGS_MIN_TIME_SEC)
        || (record->target_time_sec > SETTINGS_MAX_TIME_SEC))
        {
            return 0u;
        }
    if (record->speed_percent > SETTINGS_MAX_SPEED_PERCENT)
        {
            return 0u;
        }

    if (record->version == SETTINGS_VERSION &&
        (record->auto_reverse_enabled > 1u ||
         record->auto_reverse_interval_sec < 5u ||
         record->auto_reverse_interval_sec > 300u ||
         record->auto_reverse_interval_sec % 5u != 0u)) return 0u;
    return 1u;
}

static void
settings_defaults (PersistedSettings *settings)
{
    settings->target_time_sec = 210u;
    settings->speed_percent = 72u;
    settings->auto_reverse_enabled = 0u;
    settings->auto_reverse_interval_sec = 30u;
}

void
settings_store_load (PersistedSettings *settings)
{
    const SettingsFlashRecord *record
        = (const SettingsFlashRecord *)SETTINGS_FLASH_PAGE_ADDRESS;

    settings_defaults (settings);
    if (settings_record_valid (record) != 0u)
        {
            settings->target_time_sec = record->target_time_sec;
            settings->speed_percent = (uint8_t)record->speed_percent;
            if (record->version == SETTINGS_VERSION) {
                settings->auto_reverse_enabled = (uint8_t)record->auto_reverse_enabled;
                settings->auto_reverse_interval_sec = record->auto_reverse_interval_sec;
            }
        }
    else
        {
            settings_defaults (settings);
        }
}

uint8_t
settings_store_save (const PersistedSettings *settings)
{
    SettingsFlashRecord record;
    FLASH_Status status;
    uint32_t address;
    const uint16_t *words;
    uint8_t word_index;

    if ((settings->target_time_sec < SETTINGS_MIN_TIME_SEC)
        || (settings->target_time_sec > SETTINGS_MAX_TIME_SEC))
        {
            return 0u;
        }
    if (settings->speed_percent > SETTINGS_MAX_SPEED_PERCENT)
        {
            return 0u;
        }

    if (settings->auto_reverse_enabled > 1u ||
        settings->auto_reverse_interval_sec < 5u ||
        settings->auto_reverse_interval_sec > 300u ||
        settings->auto_reverse_interval_sec % 5u != 0u) return 0u;

    record.magic = SETTINGS_MAGIC;
    record.version = SETTINGS_VERSION;
    record.target_time_sec = settings->target_time_sec;
    record.speed_percent = settings->speed_percent;
    record.auto_reverse_enabled = settings->auto_reverse_enabled;
    record.auto_reverse_interval_sec = settings->auto_reverse_interval_sec;
    record.checksum = 0u;
    record.checksum = settings_record_checksum (&record);

    FLASH_Unlock ();
    FLASH_ClearFlag (FLASH_FLAG_BSY | FLASH_FLAG_EOP | FLASH_FLAG_WRPRTERR);

    status = FLASH_ErasePage (SETTINGS_FLASH_PAGE_ADDRESS);
    if (status != FLASH_COMPLETE)
        {
            FLASH_Lock ();
            return 0u;
        }

    words = (const uint16_t *)&record;
    address = SETTINGS_FLASH_PAGE_ADDRESS;
    for (word_index = 0u; word_index < (sizeof (record) / sizeof (uint16_t));
         ++word_index)
        {
            status = FLASH_ProgramHalfWord (address, words[word_index]);
            if (status != FLASH_COMPLETE)
                {
                    FLASH_Lock ();
                    return 0u;
                }
            address += 2u;
        }

    status = FLASH_WaitForLastOperation (SETTINGS_FLASH_TIMEOUT);
    FLASH_Lock ();

    return status == FLASH_COMPLETE ? 1u : 0u;
}
