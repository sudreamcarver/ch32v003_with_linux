#include "app.h"

#include "buzzer.h"
#include "motor.h"
#include "settings_store.h"
#include "timebase.h"

#define APP_BOOT_TICKS 100u
#define APP_TICKS_PER_SECOND 100u
#define APP_MIN_TIME_SEC 10u
#define APP_MAX_TIME_SEC 3599u
#define APP_BUZZER_TICKS_3S 300u
#define APP_TIME_STEP_SEC 5u
#define APP_SPEED_STEP_PERCENT 5u

/* 10 ms scheduling for intervals; coast uses wall time so catch-up ticks
 * after an OLED transfer can never shorten the physical stop interval. */
#define APP_REVERSE_COAST_MS 300u

static void
app_save_settings (const AppState *app)
{
    (void)settings_store_save (&(PersistedSettings){
        app->target_time_sec, app->speed_percent,
        app->auto_reverse_enabled, app->auto_reverse_interval_sec });
}

static void
app_update_coast_time (AppState *app)
{
    uint32_t now = timebase_ticks ();
    uint32_t elapsed = now - app->reverse_coast_stamp;
    app->reverse_coast_stamp = now;
    if (elapsed >= app->reverse_coast_ms) app->reverse_coast_ms = 0u;
    else app->reverse_coast_ms -= (uint16_t)elapsed;
}

static void
app_auto_reverse_tick (AppState *app)
{
    if (!app->auto_reverse_enabled) return;
    if (app->reverse_coast_ms != 0u) {
        app_update_coast_time (app);
        if (app->reverse_coast_ms == 0u) {
            app->motor_direction ^= 1u;
            app->motor_running = 1u;
            motor_apply_command (app->motor_direction ? MOTOR_CMD_RUN_REV : MOTOR_CMD_RUN_FWD,
                                 app->speed_percent);
            app->dirty = 1u;
        }
    } else if (++app->reverse_elapsed_ticks >= app->auto_reverse_interval_sec * 100u) {
        app->reverse_elapsed_ticks = 0u;
        app->reverse_coast_ms = APP_REVERSE_COAST_MS;
        app->reverse_coast_stamp = timebase_ticks ();
        app->motor_running = 0u;
        motor_apply_command (MOTOR_CMD_STOP, 0u);
        app->dirty = 1u;
    }
}

static void
app_buzzer_start (AppState *app)
{
    app->buzzer_active = 1u;
    app->buzzer_ticks = APP_BUZZER_TICKS_3S;
    buzzer_on ();
}

static void
app_buzzer_stop (AppState *app)
{
    app->buzzer_active = 0u;
    app->buzzer_ticks = 0u;
    buzzer_off ();
}

static uint8_t
app_clamp_speed (uint8_t speed)
{
    return speed > 100u ? 100u : speed;
}

static uint16_t
app_add_time_clamped (uint16_t value, uint16_t delta)
{
    uint32_t sum = (uint32_t)value + delta;
    if (sum > APP_MAX_TIME_SEC)
        {
            return APP_MAX_TIME_SEC;
        }
    return (uint16_t)sum;
}

static uint16_t
app_sub_time_clamped (uint16_t value, uint16_t delta)
{
    if (value <= (APP_MIN_TIME_SEC + delta))
        {
            if (value <= APP_MIN_TIME_SEC)
                {
                    return APP_MIN_TIME_SEC;
                }
            if ((uint16_t)(value - APP_MIN_TIME_SEC) < delta)
                {
                    return APP_MIN_TIME_SEC;
                }
        }

    if (value > delta)
        {
            value = (uint16_t)(value - delta);
        }
    else
        {
            value = APP_MIN_TIME_SEC;
        }

    if (value < APP_MIN_TIME_SEC)
        {
            value = APP_MIN_TIME_SEC;
        }
    return value;
}

static void
app_stop_process (AppState *app)
{
    app->reverse_coast_ms = 0u;
    app->reverse_elapsed_ticks = 0u;
    app->process = PROCESS_IDLE;
    app->page = PAGE_HOME;
    app->motor_running = 0u;
    app->remaining_time_sec = app->target_time_sec;
    motor_apply_command (MOTOR_CMD_STOP, 0u);
    app_buzzer_stop (app);
    app->dirty = 1u;
}

static void
app_start_process (AppState *app)
{
    app->reverse_coast_ms = 0u;
    app->reverse_elapsed_ticks = 0u;
    app->process_subticks = 0u;
    app->process = PROCESS_RUNNING;
    app->page = PAGE_RUNNING;
    app->remaining_time_sec = app->target_time_sec;
    app->motor_running = 1u;
    app->buzzer_triggered_30s = 0u;
    app_buzzer_stop (app);
    motor_apply_command (app->motor_direction ? MOTOR_CMD_RUN_REV : MOTOR_CMD_RUN_FWD,
                         app->speed_percent);
    app->dirty = 1u;
}

static void
app_pause_process (AppState *app)
{
    if (app->reverse_coast_ms != 0u) {
        app_update_coast_time (app);
        if (app->reverse_coast_ms == 0u) app->reverse_coast_ms = 1u;
    }
    app->process = PROCESS_PAUSED;
    app->page = PAGE_PAUSED;
    app->motor_running = 0u;
    motor_apply_command (MOTOR_CMD_STOP, 0u);
    app->dirty = 1u;
}

static void
app_resume_process (AppState *app)
{
    app->process = PROCESS_RUNNING;
    app->page = PAGE_RUNNING;
    app->motor_running = app->reverse_coast_ms == 0u;
    app->reverse_coast_stamp = timebase_ticks ();
    if (app->reverse_coast_ms == 0u)
        {
            motor_apply_command (app->motor_direction ? MOTOR_CMD_RUN_REV : MOTOR_CMD_RUN_FWD,
                                 app->speed_percent);
        }
    app->dirty = 1u;
}

static void
app_complete_process (AppState *app)
{
    app->reverse_coast_ms = 0u;
    app->reverse_elapsed_ticks = 0u;
    app->process = PROCESS_COMPLETE;
    app->page = PAGE_COMPLETE;
    app->motor_running = 0u;
    motor_apply_command (MOTOR_CMD_STOP, 0u);
    app_buzzer_stop (app);
    app->dirty = 1u;
}

static void
app_enter_manual_jog (AppState *app)
{
    app->process = PROCESS_MANUAL_JOG;
    app->page = PAGE_MANUAL_JOG;
    app->jog_motor_running = 0u;
    app_buzzer_stop (app);
    motor_apply_command (MOTOR_CMD_STOP, 0u);
    app->dirty = 1u;
}

static void
app_exit_manual_jog (AppState *app)
{
    app->process = PROCESS_IDLE;
    app->page = PAGE_HOME;
    app->jog_motor_running = 0u;
    app_buzzer_stop (app);
    motor_apply_command (MOTOR_CMD_STOP, 0u);
    app->dirty = 1u;
}

static void
app_jog_apply_speed (AppState *app)
{
    if (app->jog_motor_running != 0u)
        {
            motor_apply_command (app->motor_direction == 0u ? MOTOR_CMD_RUN_FWD
                                                          : MOTOR_CMD_RUN_REV,
                                 app->jog_speed_percent);
        }
}

static void
app_toggle_direction (AppState *app)
{
    app->motor_direction ^= 1u;
    app_jog_apply_speed (app);
    app->dirty = 1u;
}

void
app_init (AppState *app)
{
    PersistedSettings settings;

    settings_store_load (&settings);

    app->page = PAGE_BOOT;
    app->process = PROCESS_IDLE;
    app->settings_cursor = SETTING_ITEM_TIME;
    app->target_time_sec = settings.target_time_sec;
    app->remaining_time_sec = settings.target_time_sec;
    app->edit_time_backup = settings.target_time_sec;
    app->speed_percent = settings.speed_percent;
    app->edit_speed_backup = settings.speed_percent;
    app->motor_running = 0u;
    app->motor_direction = 0u;
    app->jog_speed_percent = 35u;
    app->jog_motor_running = 0u;
    app->edit_direction_backup = 0u;
    app->buzzer_active = 0u;
    app->buzzer_triggered_30s = 0u;
    app->dirty = 1u;
    app->boot_ticks = 0u;
    app->buzzer_ticks = 0u;
    app->error_code = 0u;
    app->auto_reverse_enabled = settings.auto_reverse_enabled;
    app->auto_reverse_interval_sec = settings.auto_reverse_interval_sec;
    app->auto_reverse_cursor = 0u;
    app->edit_interval_backup = settings.auto_reverse_interval_sec;
    app->process_subticks = 0u;
    app->reverse_elapsed_ticks = 0u;
    app->reverse_coast_ms = 0u;
    app->reverse_coast_stamp = 0u;
}

void
app_tick_10ms (AppState *app)
{

    if (app->page == PAGE_BOOT)
        {
            if (app->boot_ticks < 0xffffu)
                {
                    app->boot_ticks++;
                }
            if (app->boot_ticks >= APP_BOOT_TICKS)
                {
                    app->page = PAGE_HOME;
                    app->dirty = 1u;
                }
        }

    if (app->process == PROCESS_RUNNING)
        {
            app->process_subticks++;
            if (app->process_subticks >= APP_TICKS_PER_SECOND)
                {
                    app->process_subticks = 0u;
                    if (app->remaining_time_sec > 0u)
                        {
                            app->remaining_time_sec--;
                            app->dirty = 1u;
                            if ((app->remaining_time_sec == 30u)
                                && (app->buzzer_triggered_30s == 0u))
                                {
                                    app->buzzer_triggered_30s = 1u;
                                    app_buzzer_start (app);
                                }
                            if (app->remaining_time_sec == 0u)
                                {
                                    app_complete_process (app);
                                }
                        }
                }
        }

    if (app->process == PROCESS_RUNNING) app_auto_reverse_tick (app);

    if (app->buzzer_active != 0u)
        {
            if (app->buzzer_ticks > 0u)
                {
                    app->buzzer_ticks--;
                }
            if (app->buzzer_ticks == 0u)
                {
                    app_buzzer_stop (app);
                }
        }
}

void
app_handle_event (AppState *app, KeyEvent event)
{
    if (event == KEY_EVENT_NONE)
        {
            return;
        }

    switch (app->page)
        {
        case PAGE_HOME:
            if (event == KEY_EVENT_CLICK)
                {
                    app_start_process (app);
                }
            else if (event == KEY_EVENT_LONG_PRESS)
                {
                    app->page = PAGE_SETTINGS;
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_DOUBLE_CLICK)
                {
                    app_enter_manual_jog (app);
                }
            break;

        case PAGE_SETTINGS:
            if (event == KEY_EVENT_ROTATE_CW)
                {
                    if (app->settings_cursor < SETTING_ITEM_DONE)
                        {
                            app->settings_cursor
                                = (SettingItem)(app->settings_cursor + 1);
                            app->dirty = 1u;
                        }
                }
            else if (event == KEY_EVENT_ROTATE_CCW)
                {
                    if (app->settings_cursor > SETTING_ITEM_TIME)
                        {
                            app->settings_cursor
                                = (SettingItem)(app->settings_cursor - 1);
                            app->dirty = 1u;
                        }
                }
            else if (event == KEY_EVENT_CLICK)
                {
                    if (app->settings_cursor == SETTING_ITEM_TIME)
                        {
                            app->edit_time_backup = app->target_time_sec;
                            app->page = PAGE_EDIT_TIME;
                        }
                    else if (app->settings_cursor == SETTING_ITEM_SPEED)
                        {
                            app->edit_speed_backup = app->speed_percent;
                            app->edit_direction_backup = app->motor_direction;
                            app->page = PAGE_EDIT_SPEED;
                        }
                    else if (app->settings_cursor == SETTING_ITEM_AUTO_REVERSE)
                        {
                            app->auto_reverse_cursor = 0u;
                            app->page = PAGE_AUTO_REVERSE;
                        }
                    else
                        {
                            app->page = PAGE_HOME;
                        }
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_LONG_PRESS)
                {
                    app->page = PAGE_HOME;
                    app->dirty = 1u;
                }
            break;

        case PAGE_EDIT_TIME:
            if (event == KEY_EVENT_ROTATE_CW)
                {
                    app->target_time_sec = app_add_time_clamped (
                        app->target_time_sec, APP_TIME_STEP_SEC);
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_ROTATE_CCW)
                {
                    app->target_time_sec = app_sub_time_clamped (
                        app->target_time_sec, APP_TIME_STEP_SEC);
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_CLICK)
                {
                    app->remaining_time_sec = app->target_time_sec;
                    app_save_settings (app);
                    app->page = PAGE_SETTINGS;
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_LONG_PRESS)
                {
                    app->target_time_sec = app->edit_time_backup;
                    app->page = PAGE_SETTINGS;
                    app->dirty = 1u;
                }
            break;

        case PAGE_EDIT_SPEED:
            if (event == KEY_EVENT_ROTATE_CW)
                {
                    if (app->speed_percent <= (100u - APP_SPEED_STEP_PERCENT))
                        {
                            app->speed_percent
                                = (uint8_t)(app->speed_percent
                                            + APP_SPEED_STEP_PERCENT);
                        }
                    else
                        {
                            app->speed_percent = 100u;
                        }
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_ROTATE_CCW)
                {
                    if (app->speed_percent >= APP_SPEED_STEP_PERCENT)
                        {
                            app->speed_percent
                                = (uint8_t)(app->speed_percent
                                            - APP_SPEED_STEP_PERCENT);
                        }
                    else
                        {
                            app->speed_percent = 0u;
                        }
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_DOUBLE_CLICK)
                {
                    app_toggle_direction (app);
                }
            else if (event == KEY_EVENT_CLICK)
                {
                    app->speed_percent = app_clamp_speed (app->speed_percent);
                    app_save_settings (app);
                    app->page = PAGE_SETTINGS;
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_LONG_PRESS)
                {
                    app->speed_percent = app->edit_speed_backup;
                    app->motor_direction = app->edit_direction_backup;
                    app->page = PAGE_SETTINGS;
                    app->dirty = 1u;
                }
            break;

        case PAGE_AUTO_REVERSE:
            if (event == KEY_EVENT_ROTATE_CW && app->auto_reverse_cursor < 2u)
                app->auto_reverse_cursor++;
            else if (event == KEY_EVENT_ROTATE_CCW && app->auto_reverse_cursor > 0u)
                app->auto_reverse_cursor--;
            else if (event == KEY_EVENT_LONG_PRESS)
                app->page = PAGE_SETTINGS;
            else if (event == KEY_EVENT_CLICK) {
                if (app->auto_reverse_cursor == 0u) {
                    app->auto_reverse_enabled ^= 1u;
                    app_save_settings (app);
                } else if (app->auto_reverse_cursor == 1u) {
                    app->edit_interval_backup = app->auto_reverse_interval_sec;
                    app->page = PAGE_EDIT_REVERSE_INTERVAL;
                } else app->page = PAGE_SETTINGS;
            }
            app->dirty = 1u;
            break;

        case PAGE_EDIT_REVERSE_INTERVAL:
            if (event == KEY_EVENT_ROTATE_CW && app->auto_reverse_interval_sec < 300u)
                app->auto_reverse_interval_sec += 5u;
            else if (event == KEY_EVENT_ROTATE_CCW && app->auto_reverse_interval_sec > 5u)
                app->auto_reverse_interval_sec -= 5u;
            else if (event == KEY_EVENT_CLICK) {
                app_save_settings (app);
                app->page = PAGE_AUTO_REVERSE;
            } else if (event == KEY_EVENT_LONG_PRESS) {
                app->auto_reverse_interval_sec = app->edit_interval_backup;
                app->page = PAGE_AUTO_REVERSE;
            }
            app->dirty = 1u;
            break;

        case PAGE_RUNNING:
            if (event == KEY_EVENT_CLICK)
                {
                    app_pause_process (app);
                }
            else if (event == KEY_EVENT_LONG_PRESS)
                {
                    app_stop_process (app);
                }
            break;

        case PAGE_PAUSED:
            if (event == KEY_EVENT_CLICK)
                {
                    app_resume_process (app);
                }
            else if (event == KEY_EVENT_LONG_PRESS)
                {
                    app_stop_process (app);
                }
            break;

        case PAGE_COMPLETE:
            if (event == KEY_EVENT_CLICK)
                {
                    app->process = PROCESS_IDLE;
                    app->page = PAGE_HOME;
                    app->remaining_time_sec = app->target_time_sec;
                    app_buzzer_stop (app);
                    app->dirty = 1u;
                }
            break;

        case PAGE_MANUAL_JOG:
            if (event == KEY_EVENT_ROTATE_CW)
                {
                    if (app->jog_speed_percent
                        <= (100u - APP_SPEED_STEP_PERCENT))
                        {
                            app->jog_speed_percent
                                = (uint8_t)(app->jog_speed_percent
                                            + APP_SPEED_STEP_PERCENT);
                        }
                    else
                        {
                            app->jog_speed_percent = 100u;
                        }
                    app_jog_apply_speed (app);
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_ROTATE_CCW)
                {
                    if (app->jog_speed_percent >= APP_SPEED_STEP_PERCENT)
                        {
                            app->jog_speed_percent
                                = (uint8_t)(app->jog_speed_percent
                                            - APP_SPEED_STEP_PERCENT);
                        }
                    else
                        {
                            app->jog_speed_percent = 0u;
                        }
                    app_jog_apply_speed (app);
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_CLICK)
                {
                    app->jog_motor_running ^= 1u;
                    if (app->jog_motor_running != 0u)
                        {
                            app_jog_apply_speed (app);
                        }
                    else
                        {
                            motor_apply_command (MOTOR_CMD_STOP, 0u);
                        }
                    app->dirty = 1u;
                }
            else if (event == KEY_EVENT_DOUBLE_CLICK)
                {
                    app_toggle_direction (app);
                }
            else if (event == KEY_EVENT_LONG_PRESS)
                {
                    app_exit_manual_jog (app);
                }
            break;

        case PAGE_BOOT:
            break;

        case PAGE_ERROR:
            if (event == KEY_EVENT_CLICK)
                {
                    app->process = PROCESS_IDLE;
                    app->page = PAGE_HOME;
                    app->motor_running = 0u;
                    app->error_code = 0u;
                    app_buzzer_stop (app);
                    motor_apply_command (MOTOR_CMD_STOP, 0u);
                    app->dirty = 1u;
                }
            break;

        default:
            break;
        }
}
