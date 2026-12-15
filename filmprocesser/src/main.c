#include "app.h"
#include "buzzer.h"
#include "ch32v00x_conf.h"
#include "keys.h"
#include "motor.h"
#include "ssd1306.h"
#include "timebase.h"
#include "ui_render.h"

int
main (void)
{
    AppState app;
    uint32_t last_tick;
    uint32_t tick_accum = 0u;
    uint32_t display_attempt_tick;
    uint8_t display_retry;

    SystemCoreClockUpdate ();
    Delay_Init ();
    timebase_init ();

    buzzer_init ();
    motor_init ();
    keys_init ();
    ssd1306_init ();
    app_init (&app);
    display_retry = !ui_render (&app);
    app.dirty = display_retry;
    last_tick = timebase_ticks ();
    display_attempt_tick = last_tick;

    while (1)
        {
            uint32_t now = timebase_ticks ();
            uint32_t elapsed = now - last_tick;

            if (elapsed != 0u)
                {
                    last_tick = now;

                    /* Catch up after a blocking OLED refresh.  Every elapsed
                     * tick still advances the key state machine and the 10 ms
                     * timer. */
                    if (elapsed > 1000u)
                        {
                            elapsed = 1000u;
                        }

                    while (elapsed != 0u)
                        {
                            KeyEvent event = keys_poll_1ms (app.page);

                            if (event != KEY_EVENT_NONE)
                                {
                                    app_handle_event (&app, event);
                                }

                            tick_accum++;
                            if (tick_accum >= 10u)
                                {
                                    tick_accum = 0u;
                                    app_tick_10ms (&app);
                                }

                            elapsed--;
                        }
                }

            /* A disconnected display must not starve input processing.
             * Retry failures at 100 ms intervals, keeping the newest state. */
            if (app.dirty != 0u &&
                (!display_retry ||
                 (uint32_t)(now - display_attempt_tick) >= 100u))
                {
                    display_retry = !ui_render (&app);
                    app.dirty = display_retry;
                    display_attempt_tick = timebase_ticks ();
                }
        }
}
