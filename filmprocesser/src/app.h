#ifndef APP_H
#define APP_H

#include <stdint.h>

typedef enum {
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
} SystemPage;

typedef enum {
    PROCESS_IDLE = 0,
    PROCESS_RUNNING,
    PROCESS_PAUSED,
    PROCESS_COMPLETE,
    PROCESS_ERROR,
    PROCESS_MANUAL_JOG,
} ProcessState;

typedef enum {
    SETTING_ITEM_TIME = 0,
    SETTING_ITEM_SPEED,
    SETTING_ITEM_DONE,
    SETTING_ITEM_COUNT,
} SettingItem;

typedef enum {
    KEY_EVENT_NONE = 0,
    KEY_EVENT_A_SINGLE,
    KEY_EVENT_A_DOUBLE,
    KEY_EVENT_A_HOLD,
    KEY_EVENT_B_SINGLE,
    KEY_EVENT_B_DOUBLE,
    KEY_EVENT_B_HOLD,
    KEY_EVENT_C_SINGLE,
    KEY_EVENT_C_DOUBLE,
    KEY_EVENT_C_HOLD,
    KEY_EVENT_ABC_COMBO,
} KeyEvent;

typedef struct {
    SystemPage page;
    ProcessState process;
    SettingItem settings_cursor;
    uint16_t target_time_sec;
    uint16_t remaining_time_sec;
    uint8_t speed_percent;
    uint8_t motor_running;
    uint8_t motor_direction;
    uint8_t jog_speed_percent;
    uint8_t jog_motor_running;
    uint8_t jog_direction;
    uint8_t buzzer_active;
    uint8_t buzzer_triggered_30s;
    uint8_t dirty;
    uint16_t boot_ticks;
    uint16_t buzzer_ticks;
    uint8_t error_code;
} AppState;

void app_init(AppState *app);
void app_tick_10ms(AppState *app);
void app_handle_event(AppState *app, KeyEvent event);

#endif
