#include "ui_render.h"

#include "ssd1306.h"

static uint8_t center_big_text_x(const char *str)
{
    uint8_t len = 0u;
    uint16_t width;

    while ((str != 0) && (str[len] != '\0')) {
        ++len;
    }

    width = (uint16_t)len * SSD1306_BIG_FONT_WIDTH;
    if (width >= SSD1306_WIDTH) {
        return 0u;
    }

    return (uint8_t)((SSD1306_WIDTH - width) / 2u);
}

static void format_time_mmss(uint16_t total_seconds, char *out)
{
    uint16_t minutes = total_seconds / 60u;
    uint16_t seconds = total_seconds % 60u;

    out[0] = (char)('0' + ((minutes / 10u) % 10u));
    out[1] = (char)('0' + (minutes % 10u));
    out[2] = ':';
    out[3] = (char)('0' + (seconds / 10u));
    out[4] = (char)('0' + (seconds % 10u));
    out[5] = '\0';
}

static void format_speed_percent(uint8_t percent, char *out)
{
    if (percent > 100u) {
        percent = 100u;
    }

    if (percent == 100u) {
        out[0] = '1';
        out[1] = '0';
        out[2] = '0';
        out[3] = '%';
        out[4] = '\0';
    } else {
        out[0] = (char)('0' + (percent / 10u));
        out[1] = (char)('0' + (percent % 10u));
        out[2] = '%';
        out[3] = '\0';
    }
}

static void render_boot(void)
{
    ssd1306_write_big_string_at(center_big_text_x("FILM"), 0u, "FILM");
    ssd1306_write_big_string_at(center_big_text_x("CH32V003"), 2u, "CH32V003");
    ssd1306_write_big_string_at(center_big_text_x("BOOTING"), 4u, "BOOTING");
}

static void render_home(const AppState *app)
{
    char time_buf[6];
    char speed_buf[5];

    format_time_mmss(app->target_time_sec, time_buf);
    format_speed_percent(app->speed_percent, speed_buf);

    ssd1306_write_string_at(0u, 0u, "HOME");
    ssd1306_write_string_at(0u, 2u, "Target Time ");
    ssd1306_write_string_at(12u, 2u, time_buf);
    ssd1306_write_string_at(0u, 3u, "Speed");
    ssd1306_write_string_at(12u, 3u, speed_buf);
    ssd1306_write_string_at(0u, 5u, "System Ready");
    ssd1306_write_string_at(0u, 6u, "Click:Run Hold:Set");
    ssd1306_write_string_at(0u, 7u, "Dbl:Manual Jog");
}

static void render_settings(const AppState *app)
{
    char time_buf[6];
    char speed_buf[5];

    format_time_mmss(app->target_time_sec, time_buf);
    format_speed_percent(app->speed_percent, speed_buf);

    ssd1306_write_string_at(0u, 0u, "SETTINGS");
    ssd1306_write_string_at(0u, 1u, app->settings_cursor == SETTING_ITEM_TIME ? "> Time" : "  Time");
    ssd1306_write_string_at(12u, 1u, time_buf);
    ssd1306_write_string_at(0u, 2u, app->settings_cursor == SETTING_ITEM_SPEED ? "> Speed" : "  Speed");
    ssd1306_write_string_at(12u, 2u, speed_buf);
    ssd1306_write_string_at(0u, 3u, app->settings_cursor == SETTING_ITEM_DONE ? "> Done" : "  Done");
    ssd1306_write_string_at(0u, 5u, "Turn:Move Click:OK");
    ssd1306_write_string_at(0u, 6u, "Hold:Home");
}

static void render_edit_time(const AppState *app)
{
    char time_buf[6];

    format_time_mmss(app->target_time_sec, time_buf);

    ssd1306_write_string_at(0u, 0u, "EDIT TIME");
    ssd1306_write_big_string_at(center_big_text_x(time_buf), 2u, time_buf);
    ssd1306_write_string_at(4u, 5u, "Target Time");
    ssd1306_write_string_at(0u, 6u, "Turn:5s  Click:Save");
    ssd1306_write_string_at(0u, 7u, "Hold:Cancel");
}

static void render_edit_speed(const AppState *app)
{
    char speed_buf[5];

    format_speed_percent(app->speed_percent, speed_buf);

    ssd1306_write_string_at(0u, 0u, "EDIT SPEED");
    ssd1306_write_big_string_at(center_big_text_x(speed_buf), 2u, speed_buf);
    ssd1306_write_string_at(5u, 5u, "0 - 100%");
    ssd1306_write_string_at(0u, 6u, "Turn:5%  Click:Save");
    ssd1306_write_string_at(0u, 7u, "Hold:Cancel");
}

static void render_running(const AppState *app)
{
    char time_buf[6];
    char speed_buf[5];

    format_time_mmss(app->remaining_time_sec, time_buf);
    format_speed_percent(app->speed_percent, speed_buf);

    ssd1306_write_string_at(0u, 0u, "RUNNING");
    ssd1306_write_big_string_at(center_big_text_x(time_buf), 2u, time_buf);
    ssd1306_write_string_at(2u, 4u, "Speed ");
    ssd1306_write_string_at(8u, 4u, speed_buf);
    ssd1306_write_string_at(0u, 5u, "Click:Pause");
    ssd1306_write_string_at(0u, 6u, "Hold :Stop");
}

static void render_paused(const AppState *app)
{
    char time_buf[6];

    format_time_mmss(app->remaining_time_sec, time_buf);

    ssd1306_write_string_at(0u, 0u, "PAUSED");
    ssd1306_write_big_string_at(center_big_text_x(time_buf), 2u, time_buf);
    ssd1306_write_string_at(0u, 4u, "Click:Resume");
    ssd1306_write_string_at(0u, 6u, "Hold :Stop");
}

static void render_complete(const AppState *app)
{
    char time_buf[6];

    format_time_mmss(app->target_time_sec, time_buf);

    ssd1306_write_string_at(0u, 0u, "COMPLETE");
    ssd1306_write_string_at(2u, 3u, "Process Finished");
    ssd1306_write_string_at(4u, 5u, "Total ");
    ssd1306_write_string_at(10u, 5u, time_buf);
    ssd1306_write_string_at(8u, 6u, "Click:OK");
}

static void render_manual_jog(const AppState *app)
{
    char speed_buf[5];

    format_speed_percent(app->jog_speed_percent, speed_buf);

    ssd1306_write_string_at(0u, 0u, "MANUAL JOG");
    ssd1306_write_string_at(0u, 2u, "Speed : ");
    ssd1306_write_string_at(8u, 2u, speed_buf);
    ssd1306_write_string_at(0u, 3u, "Dir   : ");
    ssd1306_write_string_at(8u, 3u, app->jog_direction == 0u ? "FWD" : "REV");
    ssd1306_write_string_at(0u, 4u, "Motor : ");
    ssd1306_write_string_at(8u, 4u, app->jog_motor_running != 0u ? "ON" : "OFF");
    ssd1306_write_string_at(0u, 5u, "Dbl:Dir  Hold:Exit");
    ssd1306_write_string_at(0u, 6u, "Turn:Speed Click:Run");
}

static void render_error(const AppState *app)
{
    (void)app;
    ssd1306_write_string_at(0u, 0u, "ERROR");
    ssd1306_write_string_at(4u, 3u, "MOTOR STALL");
    ssd1306_write_string_at(3u, 5u, "Check mechanism");
    ssd1306_write_string_at(8u, 6u, "Click:OK");
}

void ui_render(const AppState *app)
{
    ssd1306_clear();

    switch (app->page) {
    case PAGE_BOOT:
        render_boot();
        break;
    case PAGE_HOME:
        render_home(app);
        break;
    case PAGE_SETTINGS:
        render_settings(app);
        break;
    case PAGE_EDIT_TIME:
        render_edit_time(app);
        break;
    case PAGE_EDIT_SPEED:
        render_edit_speed(app);
        break;
    case PAGE_RUNNING:
        render_running(app);
        break;
    case PAGE_PAUSED:
        render_paused(app);
        break;
    case PAGE_COMPLETE:
        render_complete(app);
        break;
    case PAGE_MANUAL_JOG:
        render_manual_jog(app);
        break;
    case PAGE_ERROR:
    default:
        render_error(app);
        break;
    }

    ssd1306_update();
}
