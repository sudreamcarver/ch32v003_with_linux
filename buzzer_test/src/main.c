#include "ch32v00x_conf.h"

static void
Buzzer_Init (void)
{
    GPIO_InitTypeDef gpio = { 0 };

    RCC_APB2PeriphClockCmd (RCC_APB2Periph_GPIOD, ENABLE);

    gpio.GPIO_Pin = GPIO_Pin_5;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP;
    gpio.GPIO_Speed = GPIO_Speed_2MHz;
    GPIO_Init (GPIOD, &gpio);

    GPIO_ResetBits (GPIOD, GPIO_Pin_5);
}

int
main (void)
{
    SystemCoreClockUpdate ();
    Delay_Init ();
    Buzzer_Init ();

    while (1)
        {
            GPIO_SetBits (GPIOD, GPIO_Pin_5);
            Delay_Ms (500u);
            GPIO_ResetBits (GPIOD, GPIO_Pin_5);
            Delay_Ms (500u);
        }
}
