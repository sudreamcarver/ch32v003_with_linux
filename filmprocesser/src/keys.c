#include "keys.h"

#include "ch32v00x_conf.h"

/*
 * EC11 external encoder wiring (2026-12-09 PCB):
 *   A -> PD0, B -> PC3, common -> GND
 *   push switch -> PC4, other side -> GND
 * R1/R2/R3 are 4.7k pull-ups to 3.3V, so all inputs are active low.
 *
 * The fitted encoder's reported two-detent-per-event behavior matches
 * half-step operation: two quadrature transitions per detent. A full
 * electrical A/B cycle still has four transitions. A and B are captured by
 * EXTI on both edges, so an OLED refresh cannot make the decoder miss edges.
 */
#define KEY_DEBOUNCE_TICKS 15u
#define KEY_HOLD_TICKS 800u
#define KEY_DOUBLE_TICKS 250u

/* Half-step setting for the fitted encoder; full-step variants need 4. */
#define ENCODER_TRANSITIONS_PER_DETENT 2
/* Set to 1 if clockwise rotation produces ROTATE_CCW on the real hardware. */
#define ENCODER_DIRECTION_INVERTED 0

typedef struct
{
    uint8_t stable_pressed;
    uint8_t raw_pressed;
    uint8_t debounce_ticks;
    uint8_t hold_fired;
    uint16_t press_ticks;
    uint16_t click_wait_ticks;
    uint8_t click_pending;
} KeyState;

static KeyState encoder_key;
static uint8_t encoder_prev_state;
static int8_t encoder_accumulator;
static volatile int16_t encoder_pending_detents;

/* Index = (previous A/B state << 2) | current A/B state. */
static const int8_t encoder_transition_table[16] = {
    0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0,
};

static uint8_t
encoder_read_state (void)
{
    uint8_t a
        = (GPIO_ReadInputDataBit (GPIOD, GPIO_Pin_0) == Bit_RESET) ? 1u : 0u;
    uint8_t b
        = (GPIO_ReadInputDataBit (GPIOC, GPIO_Pin_3) == Bit_RESET) ? 1u : 0u;

    return (uint8_t)((a << 1) | b);
}

static uint8_t
encoder_button_read (void)
{
    return GPIO_ReadInputDataBit (GPIOC, GPIO_Pin_4) == Bit_RESET;
}

static void
keys_gpio_init (void)
{
    GPIO_InitTypeDef gpio = { 0 };

    RCC_APB2PeriphClockCmd (RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOC,
                            ENABLE);

    gpio.GPIO_Pin = GPIO_Pin_0;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init (GPIOD, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_3 | GPIO_Pin_4;
    gpio.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init (GPIOC, &gpio);
}

static void
encoder_process_state (uint8_t state)
{
    uint8_t index = (uint8_t)((encoder_prev_state << 2) | state);
    int8_t delta = encoder_transition_table[index];

    encoder_prev_state = state;
    encoder_accumulator = (int8_t)(encoder_accumulator + delta);

    if (encoder_accumulator >= ENCODER_TRANSITIONS_PER_DETENT)
        {
            encoder_accumulator = (int8_t)(encoder_accumulator
                                           - ENCODER_TRANSITIONS_PER_DETENT);
            if (encoder_pending_detents < 32767)
                {
                    encoder_pending_detents++;
                }
        }
    else if (encoder_accumulator <= -ENCODER_TRANSITIONS_PER_DETENT)
        {
            encoder_accumulator = (int8_t)(encoder_accumulator
                                           + ENCODER_TRANSITIONS_PER_DETENT);
            if (encoder_pending_detents > -32768)
                {
                    encoder_pending_detents--;
                }
        }
}

static void
keys_exti_init (void)
{
    EXTI_InitTypeDef exti = { 0 };
    NVIC_InitTypeDef nvic = { 0 };

    RCC_APB2PeriphClockCmd (RCC_APB2Periph_AFIO, ENABLE);

    /* A = PD0 -> EXTI0, B = PC3 -> EXTI3; both use EXTI7_0_IRQn. */
    GPIO_EXTILineConfig (GPIO_PortSourceGPIOD, GPIO_PinSource0);
    GPIO_EXTILineConfig (GPIO_PortSourceGPIOC, GPIO_PinSource3);

    exti.EXTI_Line = EXTI_Line0 | EXTI_Line3;
    exti.EXTI_Mode = EXTI_Mode_Interrupt;
    exti.EXTI_Trigger = EXTI_Trigger_Rising_Falling;
    exti.EXTI_LineCmd = ENABLE;
    EXTI_Init (&exti);

    /* Do not inherit an edge that occurred while the pins were being set up.
     */
    EXTI_ClearITPendingBit (EXTI_Line0 | EXTI_Line3);

    nvic.NVIC_IRQChannel = EXTI7_0_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 0;
    nvic.NVIC_IRQChannelSubPriority = 0;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init (&nvic);
}

void EXTI7_0_IRQHandler (void)
    __attribute__ ((interrupt ("WCH-Interrupt-fast")));

void
EXTI7_0_IRQHandler (void)
{
    uint8_t handled = 0u;

    /*
     * Clear the flag before reading the pins. If a new edge arrives while
     * this handler is running, its flag is set again and the handler is
     * re-entered instead of the edge being lost.
     */
    if (EXTI_GetITStatus (EXTI_Line0) != RESET)
        {
            EXTI_ClearITPendingBit (EXTI_Line0);
            handled = 1u;
        }
    if (EXTI_GetITStatus (EXTI_Line3) != RESET)
        {
            EXTI_ClearITPendingBit (EXTI_Line3);
            handled = 1u;
        }

    if (handled != 0u)
        {
            encoder_process_state (encoder_read_state ());
        }
}

static int8_t
encoder_take_pending (void)
{
    int8_t event = 0;

    /* Keep the count and the ISR update atomic. Pending EXTI edges stay
     * latched and are serviced as soon as the interrupt is re-enabled. */
    NVIC_DisableIRQ (EXTI7_0_IRQn);
    if (encoder_pending_detents > 0)
        {
            encoder_pending_detents--;
            event = 1;
        }
    else if (encoder_pending_detents < 0)
        {
            encoder_pending_detents++;
            event = -1;
        }
    NVIC_EnableIRQ (EXTI7_0_IRQn);

    return event;
}

static KeyEvent
encoder_button_update (uint8_t raw_pressed, uint8_t enable_double_click)
{
    KeyEvent event = KEY_EVENT_NONE;

    if (raw_pressed != encoder_key.raw_pressed)
        {
            encoder_key.raw_pressed = raw_pressed;
            encoder_key.debounce_ticks = 0u;
        }
    else if (encoder_key.debounce_ticks < KEY_DEBOUNCE_TICKS)
        {
            encoder_key.debounce_ticks++;
        }

    if ((encoder_key.debounce_ticks >= KEY_DEBOUNCE_TICKS)
        && (encoder_key.stable_pressed != encoder_key.raw_pressed))
        {
            encoder_key.stable_pressed = encoder_key.raw_pressed;

            if (encoder_key.stable_pressed != 0u)
                {
                    encoder_key.press_ticks = 0u;
                    encoder_key.hold_fired = 0u;
                }
            else
                {
                    if (encoder_key.hold_fired == 0u)
                        {
                            if (enable_double_click != 0u)
                                {
                                    if (encoder_key.click_pending != 0u)
                                        {
                                            encoder_key.click_pending = 0u;
                                            encoder_key.click_wait_ticks = 0u;
                                            event = KEY_EVENT_DOUBLE_CLICK;
                                        }
                                    else
                                        {
                                            encoder_key.click_pending = 1u;
                                            encoder_key.click_wait_ticks
                                                = KEY_DOUBLE_TICKS;
                                        }
                                }
                            else
                                {
                                    encoder_key.click_pending = 0u;
                                    encoder_key.click_wait_ticks = 0u;
                                    event = KEY_EVENT_CLICK;
                                }
                        }
                    encoder_key.press_ticks = 0u;
                }
        }

    if ((encoder_key.stable_pressed != 0u) && (encoder_key.hold_fired == 0u))
        {
            if (encoder_key.press_ticks < 0xffffu)
                {
                    encoder_key.press_ticks++;
                }
            if (encoder_key.press_ticks >= KEY_HOLD_TICKS)
                {
                    encoder_key.hold_fired = 1u;
                    encoder_key.click_pending = 0u;
                    encoder_key.click_wait_ticks = 0u;
                    event = KEY_EVENT_LONG_PRESS;
                }
        }

    if ((event == KEY_EVENT_NONE) && (encoder_key.click_pending != 0u)
        && (encoder_key.stable_pressed == 0u))
        {
            if (encoder_key.click_wait_ticks > 0u)
                {
                    encoder_key.click_wait_ticks--;
                    if (encoder_key.click_wait_ticks == 0u)
                        {
                            encoder_key.click_pending = 0u;
                            event = KEY_EVENT_CLICK;
                        }
                }
        }

    return event;
}

void
keys_init (void)
{
    keys_gpio_init ();
    encoder_key = (KeyState){ 0 };
    encoder_prev_state = encoder_read_state ();
    encoder_accumulator = 0;
    encoder_pending_detents = 0;
    keys_exti_init ();
}

KeyEvent
keys_poll_1ms (SystemPage page)
{
    int8_t step = encoder_take_pending ();

    if (step > 0)
        {
#if ENCODER_DIRECTION_INVERTED
            return KEY_EVENT_ROTATE_CCW;
#else
            return KEY_EVENT_ROTATE_CW;
#endif
        }

    if (step < 0)
        {
#if ENCODER_DIRECTION_INVERTED
            return KEY_EVENT_ROTATE_CW;
#else
            return KEY_EVENT_ROTATE_CCW;
#endif
        }

    return encoder_button_update (
        encoder_button_read (),
        (page == PAGE_HOME || page == PAGE_MANUAL_JOG || page == PAGE_EDIT_SPEED) ? 1u : 0u);
}
