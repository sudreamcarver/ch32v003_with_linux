#include "ui_render.h"
#include "ssd1306.h"

/* Procedural seven-segment face: 38 bytes of shape data, no bitmap font. */
static void digit(uint8_t x, uint8_t value)
{
    static const uint8_t masks[10] = {
        0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f
    };
    static const uint8_t segments[7][4] = {
        {3,0,12,3}, {15,3,3,9}, {15,15,3,9}, {3,24,12,3},
        {0,15,3,9}, {0,3,3,9}, {3,12,12,3}
    };
    uint8_t i;
    for (i = 0; i < 7u; ++i) {
        if (masks[value % 10u] & (1u << i)) {
            ssd1306_fill_rect(x + segments[i][0], 17u + segments[i][1],
                              segments[i][2], segments[i][3]);
        }
    }
}

static void time_text(uint16_t seconds, char *out)
{
    uint16_t minutes = seconds / 60u;
    out[0] = '0' + minutes / 10u % 10u;
    out[1] = '0' + minutes % 10u;
    out[2] = ':';
    out[3] = '0' + seconds % 60u / 10u;
    out[4] = '0' + seconds % 10u;
    out[5] = '\0';
}

static void speed_text(uint8_t speed, char *out)
{
    if (speed > 100u) speed = 100u;
    if (speed == 100u) *out++ = '1';
    *out++ = '0' + speed / 10u % 10u;
    *out++ = '0' + speed % 10u;
    *out++ = '%';
    *out = '\0';
}

/* Eight-byte monochrome symbols; drawn into the existing framebuffer. */
typedef enum {
    ICON_CLOCK, ICON_BACK, ICON_CW, ICON_CCW, ICON_PUSH, ICON_FILM, ICON_TURN
} Icon;

static void icon(uint8_t x, uint8_t y, Icon id)
{
    static const uint8_t shapes[][8] = {
        {0x3c,0x42,0x89,0x89,0x8d,0x81,0x42,0x3c}, /* clock */
        {0x10,0x30,0x7e,0xff,0x7e,0x30,0x10,0x00}, /* back */
        {0x3c,0x42,0x81,0x85,0x87,0x80,0x42,0x3c}, /* clockwise */
        {0x3c,0x42,0x81,0xa1,0xe1,0x01,0x42,0x3c}, /* counterclockwise */
        {0x18,0x18,0x7e,0x3c,0x18,0x00,0x7e,0x42}, /* press */
        {0xff,0xa5,0xff,0x81,0x81,0xff,0xa5,0xff}, /* film */
        {0x24,0x66,0xff,0x66,0x24,0x00,0x18,0x18}  /* turn */
    };
    uint8_t row, col;
    for (row = 0u; row < 8u; ++row) {
        for (col = 0u; col < 8u; ++col) {
            if (shapes[id][row] & (0x80u >> col))
                ssd1306_fill_rect(x + col, y + row, 1u, 1u);
        }
    }
}

static void header(const char *title, const char *status)
{
    uint8_t len = 0u, column;
    while (status[len]) ++len;
    column = SSD1306_TEXT_COLUMNS - len;
    ssd1306_write_string_at(1u, 0u, title);
    ssd1306_write_string_at(column, 0u, status);
    ssd1306_invert_rect(column * 6u - 2u, 0u, len * 6u + 3u, 9u);
    ssd1306_fill_rect(4u, 12u, 120u, 1u);
}

/* One/two dots = click/double click; a solid underline = hold.
 * The action is written beside its gesture, using the same grid throughout. */
static void action(uint8_t column, uint8_t gesture, const char *label)
{
    uint8_t x = column * SSD1306_FONT_WIDTH;
    icon(x, 48u, ICON_PUSH);
    if (gesture == 0u) ssd1306_fill_rect(x, 58u, 8u, 1u);
    else {
        ssd1306_fill_rect(x + 2u, 58u, 2u, 1u);
        if (gesture == 2u) ssd1306_fill_rect(x + 6u, 58u, 2u, 1u);
    }
    ssd1306_write_string_at(column + 2u, 6u, label);
}

static void actions(const char *click, const char *hold)
{
    action(1u, 1u, click);
    action(12u, 0u, hold);
}

static void time_face(uint16_t seconds)
{
    char text[6];
    time_text(seconds, text);
    digit(18u, text[0] - '0');
    digit(40u, text[1] - '0');
    digit(70u, text[3] - '0');
    digit(92u, text[4] - '0');
    ssd1306_fill_rect(62u, 24u, 3u, 3u);
    ssd1306_fill_rect(62u, 35u, 3u, 3u);
}

static void speed_face(uint8_t speed)
{
    if (speed > 100u) speed = 100u;
    if (speed == 100u) digit(24u, 1u);
    digit(46u, speed / 10u % 10u);
    digit(68u, speed % 10u);
    ssd1306_write_string_at(16u, 4u, "%");
}

static void speed_note(uint8_t speed, uint8_t direction)
{
    char text[5];
    speed_text(speed, text);
    icon(42u, 0u, direction ? ICON_CCW : ICON_CW);
    ssd1306_write_string_at(9u, 0u, text);
}

static void settings(const AppState *app)
{
    static const uint8_t rows[4] = {2u, 3u, 4u, 6u};
    char time[6], speed[5];
    time_text(app->target_time_sec, time);
    speed_text(app->speed_percent, speed);
    header("SETTINGS", "SET");
    icon(12u, 16u, ICON_CLOCK);
    ssd1306_write_string_at(4u, 2u, "TIME");
    ssd1306_write_string_at(14u, 2u, time);
    icon(12u, 24u, app->motor_direction ? ICON_CCW : ICON_CW);
    ssd1306_write_string_at(4u, 3u, "SPEED");
    ssd1306_write_string_at(14u, 3u, speed);
    icon(12u, 32u, ICON_TURN);
    ssd1306_write_string_at(4u, 4u, "AUTO REV");
    ssd1306_write_string_at(16u, 4u, app->auto_reverse_enabled ? "ON" : "OFF");
    icon(12u, 48u, ICON_BACK);
    ssd1306_write_string_at(4u, 6u, "BACK");
    if (app->settings_cursor < SETTING_ITEM_COUNT)
        ssd1306_invert_rect(6u, rows[app->settings_cursor] * 8u, 116u, 8u);
}

static void auto_settings(const AppState *app)
{
    char time[6];
    time_text(app->auto_reverse_interval_sec, time);
    header("AUTO REV", "SET");
    ssd1306_write_string_at(2u, 2u, "ENABLED");
    ssd1306_write_string_at(16u, 2u, app->auto_reverse_enabled ? "ON" : "OFF");
    ssd1306_write_string_at(2u, 4u, "INTERVAL");
    ssd1306_write_string_at(14u, 4u, time);
    ssd1306_write_string_at(2u, 6u, "BACK");
    if (app->auto_reverse_cursor < 3u)
        ssd1306_invert_rect(6u, 15u + app->auto_reverse_cursor * 16u, 116u, 9u);
}

uint8_t ui_render(const AppState *app)
{
    ssd1306_clear();
    switch (app->page) {
    case PAGE_BOOT:
        header("DARKROOM", "FILM");
        time_face(0u);
        icon(60u, 54u, ICON_FILM);
        break;
    case PAGE_HOME:
        header("FILM", "READY");
        speed_note(app->speed_percent, app->motor_direction);
        if (app->auto_reverse_enabled) ssd1306_write_string_at(14u, 0u, "A");
        time_face(app->target_time_sec);
        action(1u, 1u, "RUN");
        action(8u, 2u, "JOG");
        action(15u, 0u, "SET");
        break;
    case PAGE_SETTINGS:
        settings(app);
        break;
    case PAGE_AUTO_REVERSE:
        auto_settings(app);
        break;
    case PAGE_EDIT_REVERSE_INTERVAL:
        header("INTERVAL", "EDIT");
        time_face(app->auto_reverse_interval_sec);
        actions("SAVE", "CANCEL");
        break;
    case PAGE_EDIT_TIME:
        header("TIME", "EDIT");
        time_face(app->target_time_sec);
        icon(54u, 0u, ICON_TURN);
        ssd1306_write_string_at(11u, 0u, "5s");
        actions("SAVE", "CANCEL");
        break;
    case PAGE_EDIT_SPEED:
        header("SPEED", "EDIT");
        speed_face(app->speed_percent);
        icon(54u, 0u, app->motor_direction ? ICON_CCW : ICON_CW);
        ssd1306_write_string_at(11u, 0u, "5%");
        action(0u, 1u, "SAVE");
        action(7u, 2u, "DIR");
        action(13u, 0u, "CANCEL");
        break;
    case PAGE_RUNNING:
    case PAGE_PAUSED:
        header("TIMER", app->page == PAGE_PAUSED ? "PAUSE" :
               (app->reverse_coast_ms ? "WAIT" : "RUN"));
        time_face(app->remaining_time_sec);
        speed_note(app->speed_percent, app->motor_direction);
        if (app->auto_reverse_enabled) ssd1306_write_string_at(14u, 0u, "A");
        actions(app->page == PAGE_RUNNING ? "PAUSE" : "RESUME", "STOP");
        break;
    case PAGE_COMPLETE:
        header("DARKROOM", "DONE");
        time_face(app->target_time_sec);
        action(7u, 1u, "BACK");
        break;
    case PAGE_MANUAL_JOG:
        header("MANUAL", app->jog_motor_running ? "ON" : "OFF");
        icon(80u, 1u, app->motor_direction ? ICON_CCW : ICON_CW);
        speed_face(app->jog_speed_percent);
        action(1u, 1u, app->jog_motor_running ? "STOP" : "RUN");
        action(8u, 2u, "DIR");
        action(15u, 0u, "EXIT");
        break;
    case PAGE_ERROR:
    default:
        header("DARKROOM", "ERROR");
        ssd1306_write_string_at(5u, 3u, "MOTOR STALL");
        action(7u, 1u, "BACK");
        break;
    }
    return ssd1306_update();
}
