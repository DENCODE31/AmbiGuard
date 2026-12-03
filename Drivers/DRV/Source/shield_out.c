/*
 * shield_out.c — D4 y buzzer de la Multifunction Shield.
 * mf_shield.c declara D4 en PB6 pero D4_On/Off escriben PA7 (D3), así que se corrige aquí.
 * Buzzer en PB3 (activo en bajo: 0 enciende, 1 apaga).
 */
#include "shield_out.h"
#include "main.h"

#define D4_PORT GPIOB
#define D4_PIN  LL_GPIO_PIN_6
#define BUZZER_PORT GPIOB
#define BUZZER_PIN LL_GPIO_PIN_3

void ShieldOut_Init(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);

    LL_GPIO_SetPinMode(D4_PORT, D4_PIN, LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinOutputType(D4_PORT, D4_PIN, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetOutputPin(D4_PORT, D4_PIN);

    LL_GPIO_SetPinMode(BUZZER_PORT, BUZZER_PIN, LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinOutputType(BUZZER_PORT, BUZZER_PIN, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetOutputPin(BUZZER_PORT, BUZZER_PIN);
}

void ShieldOut_D4On(void)     { LL_GPIO_ResetOutputPin(D4_PORT, D4_PIN); }
void ShieldOut_D4Off(void)    { LL_GPIO_SetOutputPin(D4_PORT, D4_PIN); }
void ShieldOut_D4Toggle(void) { LL_GPIO_TogglePin(D4_PORT, D4_PIN); }

void Buzzer_On(void)  { LL_GPIO_ResetOutputPin(BUZZER_PORT, BUZZER_PIN); }
void Buzzer_Off(void) { LL_GPIO_SetOutputPin(BUZZER_PORT, BUZZER_PIN); }
