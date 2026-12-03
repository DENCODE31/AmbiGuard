/*
 * tim_us.c — base de tiempo de 1 us con TIM6.
 * Contador libre de 16 bits; la resta sin signo tolera el desbordamiento.
 * APB1 sin dividir, TIM6 ve SystemCoreClock: PSC = SYSCLK/1MHz - 1 da 1 MHz.
 * Sin interrupciones: el lazo consulta TIM_US_Now() cuando lo necesita.
 */
#include "tim_us.h"
#include "main.h"
#include "stm32l4xx_ll_tim.h"

#define TIM_US_PRESCALER ((SystemCoreClock / 1000000U) - 1U)

void TIM_US_GetCalibration(uint8_t *prescaler, uint16_t *cal_ticks)
{
    if (prescaler != (uint8_t *)0) {
        *prescaler = (uint8_t)TIM_US_PRESCALER;
    }
    if (cal_ticks != (uint16_t *)0) {
        *cal_ticks = (uint16_t)(SystemCoreClock / 4000U);
    }
}

void TIM_US_Init(void)
{
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_TIM6);

    LL_TIM_SetPrescaler(TIM6, TIM_US_PRESCALER);
    LL_TIM_SetAutoReload(TIM6, 0xFFFFU);
    LL_TIM_SetCounter(TIM6, 0U);
    /* PSC y ARR estan bufferizados: UG los aplica antes de arrancar. */
    LL_TIM_GenerateEvent_UPDATE(TIM6);
    LL_TIM_EnableCounter(TIM6);
}

uint32_t TIM_US_Now(void)
{
    return (uint32_t)LL_TIM_GetCounter(TIM6);
}
