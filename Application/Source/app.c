/*
 * app.c — capa Application del proyecto final.
 * Inicialización y tres pasos del superloop: leer, decidir, actuar.
 * Solo llama a Drivers; nunca toca registros del microcontrolador.
 */
#include "app.h"
#include "fsm_monitor.h"
#include "fsm_cmd.h"
#include "fsm_display.h"
#include "uart.h"
#include "adc.h"
#include "dht11.h"
#include "systick.h"
#include "mf_shield.h"
#include "shield_out.h"

#include <stdio.h>

#define BTN_DEBOUNCE_MS 30U
#define HEARTBEAT_MS    500U
#define ALARM_BLINK_MS  200U
#define LOG_PERIOD_MS   1000U
#define LIGHT_LOW_PCT   20U
#define DHT_STALE_MS    3000U

/* Estado publicado por los sensores. ADC y DHT11 lo llenan en Inputs_Update. */
static env_data_t env = { 0, 0U, 0U, 0U };
static uint32_t adc_tick = 0U;
static uint32_t dht_valid_tick = 0U;

/* Botones: nivel filtrado, candidato estable y evento de flanco ascendente. */
static buttons_t button_event = { 0U, 0U, 0U };
static uint8_t button_level[3] = { 0U, 0U, 0U };
static uint8_t button_candidate[3] = { 0U, 0U, 0U };
static uint32_t button_tick[3] = { 0U, 0U, 0U };

static uint32_t heartbeat_tick = 0U;
static uint32_t alarm_tick = 0U;
static uint32_t log_tick = 0U;
static uint8_t alarm_on = 0U;

void App_GetEnv(env_data_t *out)
{
    if (out != (env_data_t *)0) {
        *out = env;
    }
}

void App_SetEnv(const env_data_t *in)
{
    if (in != (const env_data_t *)0) {
        env = *in;
    }
}

void App_GetButtons(buttons_t *out)
{
    if (out != (buttons_t *)0) {
        *out = button_event;
        button_event.s1 = 0U;
        button_event.s2 = 0U;
        button_event.s3 = 0U;
    }
}

void App_PeekButtons(buttons_t *out)
{
    if (out != (buttons_t *)0) {
        *out = button_event;
    }
}

void App_ConsumeS1(void)
{
    button_event.s1 = 0U;
}

void App_ConsumeS2S3(void)
{
    button_event.s2 = 0U;
    button_event.s3 = 0U;
}

static void App_ButtonUpdate(uint8_t index, uint32_t level, uint32_t now)
{
    if (level != (uint32_t)button_candidate[index]) {
        button_candidate[index] = (uint8_t)level;
        button_tick[index] = now;
        return;
    }
    if ((uint32_t)(now - button_tick[index]) < BTN_DEBOUNCE_MS) {
        return;
    }
    if (level == (uint32_t)button_level[index]) {
        return;
    }

    button_level[index] = (uint8_t)level;
    if (level != 0U) {
        if (index == 0U) {
            button_event.s1 = 1U;
        } else if (index == 1U) {
            button_event.s2 = 1U;
        } else {
            button_event.s3 = 1U;
        }
    }
}

static const char *App_StateName(mon_state_t s)
{
    switch (s) {
        case MON_IDLE:    return "IDLE";
        case MON_MONITOR: return "MON";
        case MON_ALARM:   return "ALARM";
        case MON_CONFIG:  return "CONFIG";
        default:          return "IDLE";
    }
}

static void App_BuildDisplay(uint8_t *msg, mon_state_t state)
{
    int16_t temp;
    uint8_t hum;

    temp = env.temp_c;
    if (temp < 0) {
        temp = 0;
    } else if (temp > 99) {
        temp = 99;
    }
    hum = env.hum_pct;
    if (hum > 99U) {
        hum = 99U;
    }

    if (state == MON_CONFIG) {
        uint8_t edit = Monitor_GetEdit();
        msg[0] = 'T';
        msg[1] = 'H';
        msg[2] = (uint8_t)('0' + ((edit / 10U) % 10U));
        msg[3] = (uint8_t)('0' + (edit % 10U));
        msg[4] = '\0';
    } else if (state == MON_IDLE) {
        msg[0] = '_';
        msg[1] = '_';
        msg[2] = '_';
        msg[3] = '_';
        msg[4] = '\0';
    } else {
        msg[0] = (uint8_t)('0' + ((temp / 10) % 10));
        msg[1] = (uint8_t)('0' + (temp % 10));
        msg[2] = (uint8_t)('0' + ((hum / 10U) % 10U));
        msg[3] = (uint8_t)('0' + (hum % 10U));
        msg[4] = '\0';
    }
}

void App_Init(void)
{
    /* Drivers/LIB intactos: solo se llama a su API publica. */
    Sx_Init();
    Dx_Init();
    Display_Init();

    /* D4 y buzzer: mf_shield.c no los gobierna bien, se usa Drivers/DRV. */
    ShieldOut_Init();

    D1_Off();
    D2_Off();
    D3_Off();

    UART_Init();
    ADC_Init();
    DHT11_Init();
    FSM_Display_Init();
}

void Inputs_Update(void)
{
    env_data_t local;
    uint16_t raw;
    uint8_t temp;
    uint8_t hum;
    uint32_t now;

    now = Get_Tick();

    /* Tres botones con antirrebote de 30 ms, sin delays. */
    App_ButtonUpdate(0U, S1_Scan(), now);
    App_ButtonUpdate(1U, S2_Scan(), now);
    App_ButtonUpdate(2U, S3_Scan(), now);

    /* DHT11 avanza una etapa por pasada; publica solo trama valida. */
    if (DHT11_Process(&temp, &hum) != 0U) {
        App_GetEnv(&local);
        local.temp_c = (int8_t)temp;
        local.hum_pct = hum;
        /* bit1 = DHT11 valido; habilita la evaluacion de alarma. */
        local.sensor_ok = (uint8_t)(local.sensor_ok | 0x02U);
        App_SetEnv(&local);
        dht_valid_tick = now;
    }

    /* Si fallan 3 lecturas seguidas, el bit1 cae: no se usa temperatura vieja. */
    if (((env.sensor_ok & 0x02U) != 0U) &&
        ((uint32_t)(now - dht_valid_tick) >= DHT_STALE_MS)) {
        App_GetEnv(&local);
        local.sensor_ok &= (uint8_t)~0x02U;
        App_SetEnv(&local);
    }

    /* ADC: cuatro muestras promediadas cada 100 ms. */
    if ((uint32_t)(now - adc_tick) >= 100U) {
        adc_tick = now;
        raw = ADC_ReadLdr();
        App_GetEnv(&local);
        /* Modulo LDR invertido: raw alto con oscuridad. Invertir para L=0 tapado. */
        local.light_pct = (uint8_t)(((uint32_t)(4095U - raw) * 100U) / 4095U);
        /* bit0 = ADC activo; bit1 se reserva para DHT11. */
        local.sensor_ok = (uint8_t)(local.sensor_ok | 0x01U);
        App_SetEnv(&local);
    }
}

void PSM_Process(void)
{
    FSM_Monitor();
    FSM_Cmd();
    FSM_Display();
    /* El 7 segmentos sigue vivo en Outputs_Update, independiente de la OLED. */
}

void Outputs_Update(void)
{
    uint8_t msg[5];
    env_data_t local;
    mon_state_t state;
    uint32_t now;
    char line[80];

    now = Get_Tick();
    state = Monitor_GetState();
    App_GetEnv(&local);

    /* D1: latido de 1 Hz (toggle cada 500 ms). */
    if ((uint32_t)(now - heartbeat_tick) >= HEARTBEAT_MS) {
        heartbeat_tick = now;
        D1_Toggle();
    }

    /* D2: luz baja. D3: modo CONFIG. */
    if ((state != MON_IDLE) && (local.light_pct < LIGHT_LOW_PCT)) {
        D2_On();
    } else {
        D2_Off();
    }

    if (state == MON_CONFIG) {
        D3_On();
    } else {
        D3_Off();
    }

    /* D4 y buzzer: 200 ms on/off en ALARM, apagados si MUTE. */
    if ((state == MON_ALARM) && (Monitor_IsMuted() == 0U)) {
        if ((uint32_t)(now - alarm_tick) >= ALARM_BLINK_MS) {
            alarm_tick = now;
            alarm_on = (uint8_t)(alarm_on == 0U ? 1U : 0U);
        }
        if (alarm_on != 0U) {
            ShieldOut_D4On();
            Buzzer_On();
        } else {
            ShieldOut_D4Off();
            Buzzer_Off();
        }
    } else {
        alarm_on = 0U;
        alarm_tick = now;
        ShieldOut_D4Off();
        Buzzer_Off();
    }

    /* 7 segmentos: contenido segun estado, un digito por ms en FSM_Write_D4. */
    App_BuildDisplay(msg, state);
    FSM_Write_D4(msg);

    /* LOG con marca de tiempo, solo si el comando LOG ON esta activo. */
    if ((Cmd_IsLogEnabled() != 0U) && ((uint32_t)(now - log_tick) >= LOG_PERIOD_MS)) {
        log_tick = now;
        (void)snprintf(line, sizeof(line),
                       "LOG %lu T=%d H=%u L=%u TH=%u ST=%s\r\n",
                       (unsigned long)now, (int)local.temp_c,
                       (unsigned int)local.hum_pct, (unsigned int)local.light_pct,
                       (unsigned int)Monitor_GetThreshold(), App_StateName(state));
        (void)UART_TxWrite(line);
    }

    UART_TxPump();
}
