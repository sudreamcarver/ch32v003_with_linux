#include "app.h"

#include "buzzer.h"
#include "motor.h"
#include "settings_store.h"

#define APP_BOOT_TICKS 100u
#define APP_TICKS_PER_SECOND 100u
#define APP_MIN_TIME_SEC 10u
#define APP_MAX_TIME_SEC 3599u
#define APP_BUZZER_TICKS_3S 300u

static void app_buzzer_start(AppState *app)
{
    app->buzzer_active = 1u;
    app->buzzer_ticks = APP_BUZZER_TICKS_3S;
    buzzer_on();
}

static void app_buzzer_stop(AppState *app)
{
    app->buzzer_active = 0u;
    app->buzzer_ticks = 0u;
    buzzer_off();
}

static uint8_t app_clamp_speed(uint8_t speed)
{
    return speed > 100u ? 100u : speed;
}

static uint16_t app_add_time_clamped(uint16_t value, uint16_t delta)
{
    uint32_t sum = (uint32_t)value + delta;
    if (sum > APP_MAX_TIME_SEC) {
        return APP_MAX_TIME_SEC;
    }
    return (uint16_t)sum;
}

static uint16_t app_sub_time_clamped(uint16_t value, uint16_t delta)
{
    if (value <= (APP_MIN_TIME_SEC + delta)) {
        if (value <= APP_MIN_TIME_SEC) {
            return APP_MIN_TIME_SEC;
        }
        if ((uint16_t)(value - APP_MIN_TIME_SEC) < delta) {
            return APP_MIN_TIME_SEC;
        }
    }

    if (value > delta) {
        value = (uint16_t)(value - delta);
    } else {
        value = APP_MIN_TIME_SEC;
    }

    if (value < APP_MIN_TIME_SEC) {
        value = APP_MIN_TIME_SEC;
    }
    return value;
}

static void app_stop_process(AppState *app)
{
    app->process = PROCESS_IDLE;
    app->page = PAGE_HOME;
    app->motor_running = 0u;
    app->remaining_time_sec = app->target_time_sec;
    motor_apply_command(MOTOR_CMD_STOP, 0u);
    app_buzzer_stop(app);
    app->dirty = 1u;
}

static void app_start_process(AppState *app)
{
    app->process = PROCESS_RUNNING;
    app->page = PAGE_RUNNING;
    app->remaining_time_sec = app->target_time_sec;
    app->motor_running = 1u;
    app->motor_direction = 0u;
    app->buzzer_triggered_30s = 0u;
    app_buzzer_stop(app);
    motor_apply_command(MOTOR_CMD_RUN_FWD, app->speed_percent);
    app->dirty = 1u;
}

static void app_pause_process(AppState *app)
{
    app->process = PROCESS_PAUSED;
    app->page = PAGE_PAUSED;
    app->motor_running = 0u;
    motor_apply_command(MOTOR_CMD_STOP, 0u);
    app->dirty = 1u;
}

static void app_resume_process(AppState *app)
{
    app->process = PROCESS_RUNNING;
    app->page = PAGE_RUNNING;
    app->motor_running = 1u;
    motor_apply_command(MOTOR_CMD_RUN_FWD, app->speed_percent);
    app->dirty = 1u;
}

static void app_complete_process(AppState *app)
{
    app->process = PROCESS_COMPLETE;
    app->page = PAGE_COMPLETE;
    app->motor_running = 0u;
    motor_apply_command(MOTOR_CMD_STOP, 0u);
    app_buzzer_stop(app);
    app->dirty = 1u;
}

static void app_enter_manual_jog(AppState *app)
{
    app->process = PROCESS_MANUAL_JOG;
    app->page = PAGE_MANUAL_JOG;
    app->jog_motor_running = 0u;
    app_buzzer_stop(app);
    motor_apply_command(MOTOR_CMD_STOP, 0u);
    app->dirty = 1u;
}

static void app_exit_manual_jog(AppState *app)
{
    app->process = PROCESS_IDLE;
    app->page = PAGE_HOME;
    app->jog_motor_running = 0u;
    app_buzzer_stop(app);
    motor_apply_command(MOTOR_CMD_STOP, 0u);
    app->dirty = 1u;
}

static void app_toggle_jog_direction(AppState *app)
{
    app->jog_direction ^= 1u;
    if (app->jog_motor_running != 0u) {
        motor_apply_command(app->jog_direction == 0u ? MOTOR_CMD_RUN_FWD : MOTOR_CMD_RUN_REV,
                            app->jog_speed_percent);
    }
    app->dirty = 1u;
}

void app_init(AppState *app)
{
    PersistedSettings settings;

    settings_store_load(&settings);

    app->page = PAGE_BOOT;
    app->process = PROCESS_IDLE;
    app->settings_cursor = SETTING_ITEM_TIME;
    app->target_time_sec = settings.target_time_sec;
    app->remaining_time_sec = settings.target_time_sec;
    app->speed_percent = settings.speed_percent;
    app->motor_running = 0u;
    app->motor_direction = 0u;
    app->jog_speed_percent = 35u;
    app->jog_motor_running = 0u;
    app->jog_direction = 0u;
    app->buzzer_active = 0u;
    app->buzzer_triggered_30s = 0u;
    app->dirty = 1u;
    app->boot_ticks = 0u;
    app->buzzer_ticks = 0u;
    app->error_code = 0u;
}

void app_tick_10ms(AppState *app)
{
    static uint8_t second_divider = 0u;

    if (app->page == PAGE_BOOT) {
        if (app->boot_ticks < 0xffffu) {
            app->boot_ticks++;
        }
        if (app->boot_ticks >= APP_BOOT_TICKS) {
            app->page = PAGE_HOME;
            app->dirty = 1u;
        }
    }

    if (app->process == PROCESS_RUNNING) {
        second_divider++;
        if (second_divider >= APP_TICKS_PER_SECOND) {
            second_divider = 0u;
            if (app->remaining_time_sec > 0u) {
                app->remaining_time_sec--;
                app->dirty = 1u;
                if ((app->remaining_time_sec == 30u) && (app->buzzer_triggered_30s == 0u)) {
                    app->buzzer_triggered_30s = 1u;
                    app_buzzer_start(app);
                }
                if (app->remaining_time_sec == 0u) {
                    app_complete_process(app);
                }
            }
        }
    } else {
        second_divider = 0u;
    }

    if (app->buzzer_active != 0u) {
        if (app->buzzer_ticks > 0u) {
            app->buzzer_ticks--;
        }
        if (app->buzzer_ticks == 0u) {
            app_buzzer_stop(app);
        }
    }
}

void app_handle_event(AppState *app, KeyEvent event)
{
    if (event == KEY_EVENT_NONE) {
        return;
    }

    if ((event == KEY_EVENT_ABC_COMBO) && (app->page == PAGE_HOME)) {
        app_enter_manual_jog(app);
        return;
    }

    if ((event == KEY_EVENT_ABC_COMBO) && (app->page == PAGE_MANUAL_JOG)) {
        app_exit_manual_jog(app);
        return;
    }

    switch (app->page) {
    case PAGE_HOME:
        if (event == KEY_EVENT_A_SINGLE) {
            app->page = PAGE_SETTINGS;
            app->dirty = 1u;
        } else if (event == KEY_EVENT_B_SINGLE) {
            app_start_process(app);
        }
        break;

    case PAGE_SETTINGS:
        if (event == KEY_EVENT_A_SINGLE) {
            if (app->settings_cursor == 0) {
                app->settings_cursor = (SettingItem)(SETTING_ITEM_COUNT - 1);
            } else {
                app->settings_cursor = (SettingItem)(app->settings_cursor - 1);
            }
            app->dirty = 1u;
        } else if (event == KEY_EVENT_C_SINGLE) {
            app->settings_cursor = (SettingItem)((app->settings_cursor + 1) % SETTING_ITEM_COUNT);
            app->dirty = 1u;
        } else if (event == KEY_EVENT_B_SINGLE) {
            if (app->settings_cursor == SETTING_ITEM_TIME) {
                app->page = PAGE_EDIT_TIME;
            } else if (app->settings_cursor == SETTING_ITEM_SPEED) {
                app->page = PAGE_EDIT_SPEED;
            } else {
                app->page = PAGE_HOME;
            }
            app->dirty = 1u;
        }
        break;

    case PAGE_EDIT_TIME:
        if (event == KEY_EVENT_A_SINGLE) {
            app->target_time_sec = app_sub_time_clamped(app->target_time_sec, 1u);
            app->dirty = 1u;
        } else if (event == KEY_EVENT_A_DOUBLE) {
            app->target_time_sec = app_sub_time_clamped(app->target_time_sec, 10u);
            app->dirty = 1u;
        } else if (event == KEY_EVENT_C_SINGLE) {
            app->target_time_sec = app_add_time_clamped(app->target_time_sec, 1u);
            app->dirty = 1u;
        } else if (event == KEY_EVENT_C_DOUBLE) {
            app->target_time_sec = app_add_time_clamped(app->target_time_sec, 10u);
            app->dirty = 1u;
        } else if (event == KEY_EVENT_B_SINGLE) {
            app->remaining_time_sec = app->target_time_sec;
            (void)settings_store_save(&(PersistedSettings){app->target_time_sec, app->speed_percent});
            app->page = PAGE_SETTINGS;
            app->dirty = 1u;
        }
        break;

    case PAGE_EDIT_SPEED:
        if (event == KEY_EVENT_A_SINGLE) {
            if (app->speed_percent > 0u) {
                app->speed_percent--;
                app->dirty = 1u;
            }
        } else if (event == KEY_EVENT_C_SINGLE) {
            if (app->speed_percent < 100u) {
                app->speed_percent++;
                app->dirty = 1u;
            }
        } else if (event == KEY_EVENT_B_SINGLE) {
            app->speed_percent = app_clamp_speed(app->speed_percent);
            (void)settings_store_save(&(PersistedSettings){app->target_time_sec, app->speed_percent});
            app->page = PAGE_SETTINGS;
            app->dirty = 1u;
        }
        break;

    case PAGE_RUNNING:
        if (event == KEY_EVENT_A_HOLD) {
            app_stop_process(app);
        } else if (event == KEY_EVENT_B_SINGLE) {
            app_pause_process(app);
        }
        break;

    case PAGE_PAUSED:
        if (event == KEY_EVENT_A_HOLD) {
            app_stop_process(app);
        } else if (event == KEY_EVENT_B_SINGLE) {
            app_resume_process(app);
        }
        break;

    case PAGE_COMPLETE:
        if (event == KEY_EVENT_B_SINGLE) {
            app->process = PROCESS_IDLE;
            app->page = PAGE_HOME;
            app->remaining_time_sec = app->target_time_sec;
            app_buzzer_stop(app);
            app->dirty = 1u;
        }
        break;

    case PAGE_MANUAL_JOG:
        if (event == KEY_EVENT_A_SINGLE) {
            if (app->jog_speed_percent > 0u) {
                app->jog_speed_percent--;
                if (app->jog_motor_running != 0u) {
                    motor_apply_command(app->jog_direction == 0u ? MOTOR_CMD_RUN_FWD : MOTOR_CMD_RUN_REV,
                                        app->jog_speed_percent);
                }
                app->dirty = 1u;
            }
        } else if (event == KEY_EVENT_C_SINGLE) {
            if (app->jog_speed_percent < 100u) {
                app->jog_speed_percent++;
                if (app->jog_motor_running != 0u) {
                    motor_apply_command(app->jog_direction == 0u ? MOTOR_CMD_RUN_FWD : MOTOR_CMD_RUN_REV,
                                        app->jog_speed_percent);
                }
                app->dirty = 1u;
            }
        } else if (event == KEY_EVENT_B_SINGLE) {
            app->jog_motor_running ^= 1u;
            if (app->jog_motor_running != 0u) {
                motor_apply_command(app->jog_direction == 0u ? MOTOR_CMD_RUN_FWD : MOTOR_CMD_RUN_REV,
                                    app->jog_speed_percent);
            } else {
                motor_apply_command(MOTOR_CMD_STOP, 0u);
            }
            app->dirty = 1u;
        } else if (event == KEY_EVENT_B_DOUBLE) {
            app_toggle_jog_direction(app);
        } else if (event == KEY_EVENT_B_HOLD) {
            app_exit_manual_jog(app);
        }
        break;

    case PAGE_BOOT:
        break;

    case PAGE_ERROR:
        if (event == KEY_EVENT_B_SINGLE) {
            app->process = PROCESS_IDLE;
            app->page = PAGE_HOME;
            app->motor_running = 0u;
            app->error_code = 0u;
            app_buzzer_stop(app);
            motor_apply_command(MOTOR_CMD_STOP, 0u);
            app->dirty = 1u;
        }
        break;

    default:
        break;
    }
}
