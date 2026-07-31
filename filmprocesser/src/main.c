#include "ch32v00x_conf.h"
#include "app.h"
#include "buzzer.h"
#include "keys.h"
#include "motor.h"
#include "ssd1306.h"
#include "ui_render.h"

int main(void)
{
    AppState app;

    SystemCoreClockUpdate();
    Delay_Init();

    buzzer_init();
    motor_init();
    keys_init();
    ssd1306_init();
    app_init(&app);
    ui_render(&app);
    app.dirty = 0u;

    while (1) {
        KeyEvent event = keys_poll_10ms(app.page);

        if (event != KEY_EVENT_NONE) {
            app_handle_event(&app, event);
        }

        app_tick_10ms(&app);

        if (app.dirty != 0u) {
            ui_render(&app);
            app.dirty = 0u;
        }

        Delay_Ms(10u);
    }
}
