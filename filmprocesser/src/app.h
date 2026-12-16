#ifndef APP_H
#define APP_H

#include <stdint.h>

typedef enum
{
    PAGE_BOOT = 0,
    PAGE_HOME,
    PAGE_SETTINGS,
    PAGE_EDIT_TIME,
    PAGE_EDIT_SPEED,
    PAGE_RUNNING,
    PAGE_PAUSED,
    PAGE_COMPLETE,
    PAGE_MANUAL_JOG,
    PAGE_ERROR,
    PAGE_AUTO_REVERSE,
    PAGE_EDIT_REVERSE_INTERVAL,
} SystemPage;

typedef enum
{
    PROCESS_IDLE = 0,
    PROCESS_RUNNING,
    PROCESS_PAUSED,
    PROCESS_COMPLETE,
    PROCESS_ERROR,
    PROCESS_MANUAL_JOG,
} ProcessState;

typedef enum
{
    SETTING_ITEM_TIME = 0,
    SETTING_ITEM_SPEED,
    SETTING_ITEM_AUTO_REVERSE,
    SETTING_ITEM_DONE,
    SETTING_ITEM_COUNT,
} SettingItem;

typedef enum
{
    KEY_EVENT_NONE = 0,
    KEY_EVENT_ROTATE_CW,
    KEY_EVENT_ROTATE_CCW,
    KEY_EVENT_CLICK,
    KEY_EVENT_DOUBLE_CLICK,
    KEY_EVENT_LONG_PRESS,
} KeyEvent;

typedef struct
{
    SystemPage page;
    ProcessState process;
    SettingItem settings_cursor;
    uint16_t target_time_sec;
    uint16_t remaining_time_sec;
    uint16_t edit_time_backup;
    uint8_t speed_percent;
    uint8_t edit_speed_backup;
    uint8_t motor_running;
    uint8_t motor_direction;
    uint8_t jog_speed_percent;
    uint8_t jog_motor_running;
    uint8_t edit_direction_backup;
    uint8_t buzzer_active;
    uint8_t buzzer_triggered_30s;
    uint8_t dirty;
    uint16_t boot_ticks;
    uint16_t buzzer_ticks;
    uint8_t error_code;
    uint8_t auto_reverse_enabled;
    uint8_t auto_reverse_cursor;
    uint8_t process_subticks;
    uint16_t auto_reverse_interval_sec;
    uint16_t edit_interval_backup;
    uint16_t reverse_elapsed_ticks;
    uint16_t reverse_coast_ms;
    uint32_t reverse_coast_stamp;

} AppState;

void app_init (AppState *app);
void app_tick_10ms (AppState *app);
void app_handle_event (AppState *app, KeyEvent event);

#endif
