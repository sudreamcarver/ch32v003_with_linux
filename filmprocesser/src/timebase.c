#include "timebase.h"

#include "ch32v00x_conf.h"

/*
 * TIM2 is otherwise unused on this board.  It provides a strict 1 kHz
 * timebase so OLED refreshes and other blocking work cannot slow down the
 * process timer.
 */
static volatile uint32_t timebase_tick_count;

void timebase_init(void) {
  TIM_TimeBaseInitTypeDef timer = {0};
  NVIC_InitTypeDef nvic = {0};

  RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

  timer.TIM_Prescaler = (uint16_t)(SystemCoreClock / 1000000u - 1u);
  timer.TIM_Period = 1000u - 1u;
  timer.TIM_ClockDivision = TIM_CKD_DIV1;
  timer.TIM_CounterMode = TIM_CounterMode_Up;
  timer.TIM_RepetitionCounter = 0u;
  TIM_TimeBaseInit(TIM2, &timer);

  TIM_ClearFlag(TIM2, TIM_FLAG_Update);
  TIM_ITConfig(TIM2, TIM_IT_Update, ENABLE);

  nvic.NVIC_IRQChannel = TIM2_IRQn;
  nvic.NVIC_IRQChannelPreemptionPriority = 0;
  nvic.NVIC_IRQChannelSubPriority = 1;
  nvic.NVIC_IRQChannelCmd = ENABLE;
  NVIC_Init(&nvic);

  TIM_Cmd(TIM2, ENABLE);
}

uint32_t timebase_ticks(void) {
  return timebase_tick_count;
}

void TIM2_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));

void TIM2_IRQHandler(void) {
  if (TIM_GetITStatus(TIM2, TIM_IT_Update) != RESET) {
    TIM_ClearITPendingBit(TIM2, TIM_IT_Update);
    timebase_tick_count++;
  }
}
