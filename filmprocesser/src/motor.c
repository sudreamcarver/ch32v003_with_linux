#include "motor.h"

#include "ch32v00x_conf.h"

#define MOTOR_PWM_PERIOD 999u
#define MOTOR_PWM_COUNTS (MOTOR_PWM_PERIOD + 1u)

static MotorCommand active_command = MOTOR_CMD_STOP;

static void
motor_set_pwm_percent (uint8_t speed_percent)
{
    uint16_t pulse;

    if (speed_percent > 100u)
        {
            speed_percent = 100u;
        }

    /* CCR=ARR+1 produces a genuine constant high output in PWM1 mode. */
    pulse = (uint16_t)(((uint32_t)MOTOR_PWM_COUNTS * speed_percent) / 100u);

    TIM_SetCompare1 (TIM1, pulse);
}

void
motor_init (void)
{
    GPIO_InitTypeDef gpio = { 0 };
    TIM_TimeBaseInitTypeDef tim_base = { 0 };
    TIM_OCInitTypeDef tim_oc = { 0 };

    RCC_APB2PeriphClockCmd (RCC_APB2Periph_GPIOD | RCC_APB2Periph_TIM1,
                            ENABLE);

    gpio.GPIO_Pin = GPIO_Pin_2;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init (GPIOD, &gpio);

    gpio.GPIO_Pin = GPIO_Pin_4;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init (GPIOD, &gpio);

    GPIO_ResetBits (GPIOD, GPIO_Pin_4);

    tim_base.TIM_Period = MOTOR_PWM_PERIOD;
    tim_base.TIM_Prescaler = 47u;
    tim_base.TIM_ClockDivision = TIM_CKD_DIV1;
    tim_base.TIM_CounterMode = TIM_CounterMode_Up;
    TIM_TimeBaseInit (TIM1, &tim_base);

    tim_oc.TIM_OCMode = TIM_OCMode_PWM1;
    tim_oc.TIM_OutputState = TIM_OutputState_Enable;
    tim_oc.TIM_Pulse = 0u;
    tim_oc.TIM_OCPolarity = TIM_OCPolarity_High;
    TIM_OC1Init (TIM1, &tim_oc);

    TIM_OC1PreloadConfig (TIM1, TIM_OCPreload_Enable);
    TIM_ARRPreloadConfig (TIM1, ENABLE);
    TIM_CtrlPWMOutputs (TIM1, ENABLE);
    TIM_Cmd (TIM1, ENABLE);
}

void
motor_apply_command (MotorCommand cmd, uint8_t speed_percent)
{
    if (speed_percent > 100u)
        {
            speed_percent = 100u;
        }
    if (((cmd == MOTOR_CMD_RUN_FWD) || (cmd == MOTOR_CMD_RUN_REV))
        && (speed_percent == 0u))
        {
            cmd = MOTOR_CMD_STOP;
        }

    if (cmd != active_command)
        {
            /* Apply coast before changing IN2; do not leave a stale PWM
             * preload. */
            motor_set_pwm_percent (0u);
            TIM_GenerateEvent (TIM1, TIM_EventSource_Update);
            GPIO_ResetBits (GPIOD, GPIO_Pin_4);
            if (((active_command == MOTOR_CMD_RUN_FWD)
                 && (cmd == MOTOR_CMD_RUN_REV))
                || ((active_command == MOTOR_CMD_RUN_REV)
                    && (cmd == MOTOR_CMD_RUN_FWD)))
                {
                    /* Electrical coast interval; not a guarantee of mechanical
                     * stop. */
                    Delay_Ms (20u);
                }
        }

    switch (cmd)
        {
        case MOTOR_CMD_RUN_FWD:
            GPIO_ResetBits (GPIOD, GPIO_Pin_4);
            motor_set_pwm_percent (speed_percent);
            break;

        case MOTOR_CMD_RUN_REV:
            /* IN2=1: IN1 low drives reverse, IN1 high brakes. */
            motor_set_pwm_percent ((uint8_t)(100u - speed_percent));
            TIM_GenerateEvent (TIM1, TIM_EventSource_Update);
            GPIO_SetBits (GPIOD, GPIO_Pin_4);
            break;

        case MOTOR_CMD_BRAKE:
            TIM_SetCompare1 (TIM1, MOTOR_PWM_COUNTS);
            TIM_GenerateEvent (TIM1, TIM_EventSource_Update);
            GPIO_SetBits (GPIOD, GPIO_Pin_4);
            break;

        case MOTOR_CMD_STOP:
        default:
            motor_set_pwm_percent (0u);
            TIM_GenerateEvent (TIM1, TIM_EventSource_Update);
            GPIO_ResetBits (GPIOD, GPIO_Pin_4);
            break;
        }
    active_command = cmd;
}
