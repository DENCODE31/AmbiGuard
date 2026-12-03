/*
 * main.c — proyecto_final, Estructuras Computacionales.
 * Capa Core: reloj a 80 MHz (PLL desde HSI16), tick de 1 ms y superloop por sondeo.
 * El reloj alto deja margen para sondear el DHT11 sin perder flancos de 27 us.
 * Sin delay. SysTick_Handler vive en Drivers/LIB/Source/systick.c.
 */
#include "main.h"
#include "app.h"
#include "stm32l4xx_ll_rcc.h"
#include "stm32l4xx_ll_system.h"
#include "stm32l4xx_ll_utils.h"

#define SYSCLK_HZ 80000000U

static void Clock_80MHz(void)
{
    /* 4 wait states y prefetch antes de subir el reloj. */
    LL_FLASH_SetLatency(LL_FLASH_LATENCY_4);
    while (LL_FLASH_GetLatency() != LL_FLASH_LATENCY_4) {
    }
    LL_FLASH_EnablePrefetch();

    /* HSI16 / 1 * 10 / 2 = 80 MHz. */
    LL_RCC_HSI_Enable();
    while (LL_RCC_HSI_IsReady() == 0U) {
    }
    LL_RCC_PLL_ConfigDomain_SYS(LL_RCC_PLLSOURCE_HSI, LL_RCC_PLLM_DIV_1,
                                10U, LL_RCC_PLLR_DIV_2);
    /* L4 exige habilitar la salida PLLR antes de seleccionarla como SYSCLK. */
    LL_RCC_PLL_EnableDomain_SYS();
    LL_RCC_PLL_Enable();
    while (LL_RCC_PLL_IsReady() == 0U) {
    }

    /* APB1 sin dividir: USART2 y TIM6 ven 80 MHz. */
    LL_RCC_SetAHBPrescaler(LL_RCC_SYSCLK_DIV_1);
    LL_RCC_SetAPB1Prescaler(LL_RCC_APB1_DIV_1);
    LL_RCC_SetAPB2Prescaler(LL_RCC_APB2_DIV_1);
    LL_RCC_SetSysClkSource(LL_RCC_SYS_CLKSOURCE_PLL);
    while (LL_RCC_GetSysClkSource() != LL_RCC_SYS_CLKSOURCE_STATUS_PLL) {
    }

    /* No hay system_stm32l4xx.c en el build: CMSIS no actualiza esta variable. */
    SystemCoreClock = SYSCLK_HZ;
}

int main(void)
{
    Clock_80MHz();
    LL_Init1msTick(SYSCLK_HZ);
    App_Init();

    for (;;) {
        Inputs_Update();
        PSM_Process();
        Outputs_Update();
    }
}
