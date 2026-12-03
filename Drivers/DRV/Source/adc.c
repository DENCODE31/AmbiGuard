/*
 * adc.c — ADC1 para el potenciómetro externo (PC0 = IN1) y el LDR (PC1 = IN2).
 * Capa DRV: conversión por sondeo de EOC, cuatro muestras por lectura.
 * Un canal por rank 1; se cambia el rank entre conversiones, sin DMA ni ISR.
 */
#include "adc.h"
#include "main.h"
#include "stm32l4xx_ll_adc.h"

#define ADC_SAMPLES 4U

#define ADC_CH_POT LL_ADC_CHANNEL_1
#define ADC_CH_LDR LL_ADC_CHANNEL_2

static uint16_t Adc_ConvertOnce(uint32_t channel)
{
    uint32_t guard = 100000U;
    uint16_t value;

    /* Un solo rank: cambiar de canal no requiere detener el ADC. */
    LL_ADC_REG_SetSequencerRanks(ADC1, LL_ADC_REG_RANK_1, channel);
    LL_ADC_REG_StartConversion(ADC1);

    /* EOC tarda decenas de microsegundos: sondeo con tope, nunca delay de ms. */
    while ((LL_ADC_IsActiveFlag_EOC(ADC1) == 0U) && (guard-- != 0U)) {
    }
    if (LL_ADC_IsActiveFlag_EOC(ADC1) == 0U) {
        return 0U;
    }

    value = LL_ADC_REG_ReadConversionData12(ADC1);
    LL_ADC_ClearFlag_EOC(ADC1);
    return value;
}

static uint16_t Adc_ConvertAverage(uint32_t channel)
{
    uint32_t total = 0U;
    uint8_t i;

    for (i = 0U; i < ADC_SAMPLES; i++) {
        total += Adc_ConvertOnce(channel);
    }
    return (uint16_t)(total / ADC_SAMPLES);
}

void ADC_Init(void)
{
    /* Relojes: GPIOC y el bloque común ADC1/ADC2 en AHB2. */
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOC);
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_ADC);

    /* Pines en modo analógico y con el interruptor analógico cerrado. */
    LL_GPIO_SetPinMode(GPIOC, LL_GPIO_PIN_0, LL_GPIO_MODE_ANALOG);
    LL_GPIO_EnablePinAnalogControl(GPIOC, LL_GPIO_PIN_0);
    LL_GPIO_SetPinMode(GPIOC, LL_GPIO_PIN_1, LL_GPIO_MODE_ANALOG);
    LL_GPIO_EnablePinAnalogControl(GPIOC, LL_GPIO_PIN_1);

    /* ADCCLK = HCLK/2 = 40 MHz con el sistema a 80 MHz. */
    LL_ADC_SetCommonClock(__LL_ADC_COMMON_INSTANCE(ADC1), LL_ADC_CLOCK_SYNC_PCLK_DIV2);

    LL_ADC_SetResolution(ADC1, LL_ADC_RESOLUTION_12B);
    LL_ADC_REG_SetTriggerSource(ADC1, LL_ADC_REG_TRIG_SOFTWARE);
    LL_ADC_REG_SetContinuousMode(ADC1, LL_ADC_REG_CONV_SINGLE);
    LL_ADC_REG_SetOverrun(ADC1, LL_ADC_REG_OVR_DATA_OVERWRITTEN);
    LL_ADC_REG_SetSequencerLength(ADC1, LL_ADC_REG_SEQ_SCAN_DISABLE);
    LL_ADC_REG_SetSequencerRanks(ADC1, LL_ADC_REG_RANK_1, ADC_CH_LDR);

    LL_ADC_SetChannelSamplingTime(ADC1, ADC_CH_LDR, LL_ADC_SAMPLINGTIME_47CYCLES_5);
    LL_ADC_SetChannelSamplingTime(ADC1, ADC_CH_POT, LL_ADC_SAMPLINGTIME_47CYCLES_5);

    /* Secuencia de activación: deep power down, regulador, calibración y enable. */
    LL_ADC_DisableDeepPowerDown(ADC1);
    LL_ADC_EnableInternalRegulator(ADC1);
    {
        volatile uint32_t delay = LL_ADC_DELAY_INTERNAL_REGUL_STAB_US *
                                  (SystemCoreClock / 1000000U);
        while (delay-- != 0U) {
        }
    }

    LL_ADC_StartCalibration(ADC1, LL_ADC_SINGLE_ENDED);
    while (LL_ADC_IsCalibrationOnGoing(ADC1) != 0U) {
    }
    {
        volatile uint32_t delay = LL_ADC_DELAY_CALIB_ENABLE_ADC_CYCLES;
        while (delay-- != 0U) {
        }
    }

    LL_ADC_Enable(ADC1);
    while (LL_ADC_IsActiveFlag_ADRDY(ADC1) == 0U) {
    }
}

uint16_t ADC_ReadLdr(void)
{
    return Adc_ConvertAverage(ADC_CH_LDR);
}

uint16_t ADC_ReadPotentiometer(void)
{
    return Adc_ConvertAverage(ADC_CH_POT);
}
