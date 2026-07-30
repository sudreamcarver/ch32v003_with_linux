#include "keys.h"

#include "ch32v00x_conf.h"

#define KEY_SAMPLE_PERIOD_MS 10u
#define KEY_DEBOUNCE_TICKS 3u
#define KEY_HOLD_TICKS 80u
#define KEY_DOUBLE_TICKS 30u

typedef struct {
    uint8_t stable_pressed;
    uint8_t raw_pressed;
    uint8_t debounce_ticks;
    uint8_t hold_fired;
    uint16_t press_ticks;
    uint16_t click_wait_ticks;
    uint8_t click_pending;
} KeyState;

static KeyState key_a;
static KeyState key_b;
static KeyState key_c;
static uint8_t combo_latched;

static uint8_t key_read_a(void) { return GPIO_ReadInputDataBit(GPIOD, GPIO_Pin_0) == Bit_RESET; }
static uint8_t key_read_b(void) { return GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_3) == Bit_RESET; }
static uint8_t key_read_c(void) { return GPIO_ReadInputDataBit(GPIOC, GPIO_Pin_4) == Bit_RESET; }

static void keys_gpio_init(void)
{
    GPIO_InitTypeDef gpio = {0};

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOC, ENABLE);

    gpio.GPIO_Pin = GPIO_Pin_0;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOD, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_3 | GPIO_Pin_4;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOC, &gpio);
}

static KeyEvent keys_update_one(KeyState *key, uint8_t raw_pressed, uint8_t enable_double_click,
                                KeyEvent single_event, KeyEvent double_event, KeyEvent hold_event)
{
    KeyEvent event = KEY_EVENT_NONE;

    if (raw_pressed != key->raw_pressed) {
        key->raw_pressed = raw_pressed;
        key->debounce_ticks = 0u;
    } else if (key->debounce_ticks < KEY_DEBOUNCE_TICKS) {
        key->debounce_ticks++;
    }

    if ((key->debounce_ticks >= KEY_DEBOUNCE_TICKS) && (key->stable_pressed != key->raw_pressed)) {
        key->stable_pressed = key->raw_pressed;

        if (key->stable_pressed != 0u) {
            key->press_ticks = 0u;
            key->hold_fired = 0u;
        } else {
            if (key->hold_fired == 0u) {
                if (enable_double_click != 0u) {
                    if (key->click_pending != 0u) {
                        key->click_pending = 0u;
                        key->click_wait_ticks = 0u;
                        event = double_event;
                    } else {
                        key->click_pending = 1u;
                        key->click_wait_ticks = KEY_DOUBLE_TICKS;
                    }
                } else {
                    key->click_pending = 0u;
                    key->click_wait_ticks = 0u;
                    event = single_event;
                }
            }
            key->press_ticks = 0u;
        }
    }

    if ((key->stable_pressed != 0u) && (key->hold_fired == 0u)) {
        if (key->press_ticks < 0xffffu) {
            key->press_ticks++;
        }
        if (key->press_ticks >= KEY_HOLD_TICKS) {
            key->hold_fired = 1u;
            key->click_pending = 0u;
            key->click_wait_ticks = 0u;
            event = hold_event;
        }
    }

    if ((event == KEY_EVENT_NONE) && (key->click_pending != 0u) && (key->stable_pressed == 0u)) {
        if (key->click_wait_ticks > 0u) {
            key->click_wait_ticks--;
            if (key->click_wait_ticks == 0u) {
                key->click_pending = 0u;
                event = single_event;
            }
        }
    }

    return event;
}

void keys_init(void)
{
    keys_gpio_init();
    key_a = (KeyState){0};
    key_b = (KeyState){0};
    key_c = (KeyState){0};
    combo_latched = 0u;
}

KeyEvent keys_poll_10ms(SystemPage page)
{
    uint8_t a_pressed = key_read_a();
    uint8_t b_pressed = key_read_b();
    uint8_t c_pressed = key_read_c();
    uint8_t time_edit_page = (page == PAGE_EDIT_TIME) ? 1u : 0u;
    KeyEvent event;

    if ((a_pressed != 0u) && (b_pressed != 0u) && (c_pressed != 0u)) {
        if (combo_latched == 0u) {
            combo_latched = 1u;
            key_a = (KeyState){0};
            key_b = (KeyState){0};
            key_c = (KeyState){0};
            return KEY_EVENT_ABC_COMBO;
        }
    } else {
        combo_latched = 0u;
    }

    event = keys_update_one(&key_a, a_pressed, time_edit_page, KEY_EVENT_A_SINGLE, KEY_EVENT_A_DOUBLE,
                            KEY_EVENT_A_HOLD);
    if (event != KEY_EVENT_NONE) {
        return event;
    }

    event = keys_update_one(&key_b, b_pressed, 0u, KEY_EVENT_B_SINGLE, KEY_EVENT_B_DOUBLE, KEY_EVENT_B_HOLD);
    if (event != KEY_EVENT_NONE) {
        return event;
    }

    return keys_update_one(&key_c, c_pressed, time_edit_page, KEY_EVENT_C_SINGLE, KEY_EVENT_C_DOUBLE,
                           KEY_EVENT_C_HOLD);
}
