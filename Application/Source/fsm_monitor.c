/*
 * fsm_monitor.c — dueño del estado del sistema y del umbral de alarma.
 * Una pasada por vuelta del lazo. Tiempos con Get_Tick(), sin bloqueo.
 * sensor_ok: bit0 = ADC/LDR activo, bit1 = DHT11 válido.
 */
#include "fsm_monitor.h"
#include "app.h"
#include "adc.h"
#include "systick.h"

#define TH_MIN       20U
#define TH_MAX       50U
#define POT_RAW_LO   50U
#define POT_RAW_HI   4045U
#define SENSOR_DHT   0x02U
#define CFG_ADC_MS   100U
#define CFG_TIMEOUT  10000U
#define IDLE_TIMEOUT 5000U

static mon_state_t state = MON_IDLE;
static uint8_t threshold = 30U;
static uint8_t threshold_edit = 30U;
static uint8_t muted = 0U;
static uint32_t state_tick = 0U;
static uint32_t cfg_adc_tick = 0U;

static void Monitor_ChangeState(mon_state_t next, uint32_t now)
{
    if (state == next) {
        return;
    }

    state = next;
    state_tick = now;
    cfg_adc_tick = now;

    if (state == MON_CONFIG) {
        threshold_edit = threshold;
    } else if (state == MON_ALARM) {
        /* Alarma nueva: el mute anterior no debe arrastrarse. */
        muted = 0U;
    } else if (state == MON_MONITOR) {
        muted = 0U;
    }
}

void FSM_Monitor(void)
{
    env_data_t env;
    buttons_t btn = { 0U, 0U, 0U };
    uint16_t raw;
    uint8_t candidate;
    uint32_t now;

    now = Get_Tick();
    App_GetEnv(&env);
    App_PeekButtons(&btn);
    App_ConsumeS2S3();

    switch (state) {
        case MON_IDLE:
            /* DHT11 tarda mas de 1 s: 5 s como maximo antes de pasar sin temperatura. */
            if (((env.sensor_ok & SENSOR_DHT) != 0U) ||
                ((uint32_t)(now - state_tick) >= IDLE_TIMEOUT)) {
                Monitor_ChangeState(MON_MONITOR, now);
            }
            break;

        case MON_MONITOR:
            if (btn.s3 != 0U) {
                Monitor_ChangeState(MON_CONFIG, now);
            } else if (((env.sensor_ok & SENSOR_DHT) != 0U) &&
                       ((int16_t)env.temp_c >= (int16_t)threshold)) {
                Monitor_ChangeState(MON_ALARM, now);
            }
            break;

        case MON_ALARM:
            if (btn.s2 != 0U) {
                muted = 1U;
            }
            /* S3 se ignora en ALARM. Histeresis de 1 C para salir. */
            if (((env.sensor_ok & SENSOR_DHT) != 0U) &&
                ((int16_t)env.temp_c <= (int16_t)(threshold - 1U))) {
                Monitor_ChangeState(MON_MONITOR, now);
            }
            break;

        case MON_CONFIG:
            if ((uint32_t)(now - cfg_adc_tick) >= CFG_ADC_MS) {
                cfg_adc_tick = now;
                raw = ADC_ReadPotentiometer();
                if (raw <= POT_RAW_LO) {
                    candidate = TH_MIN;
                } else if (raw >= POT_RAW_HI) {
                    candidate = TH_MAX;
                } else {
                    candidate = TH_MIN + (uint8_t)(((uint32_t)(raw - POT_RAW_LO) * (TH_MAX - TH_MIN)) / (POT_RAW_HI - POT_RAW_LO));
                }
                if (candidate != threshold_edit) {
                    threshold_edit = candidate;
                    state_tick = now;
                }
            }
            if (btn.s3 != 0U) {
                threshold = threshold_edit;
                Monitor_ChangeState(MON_MONITOR, now);
            } else if ((uint32_t)(now - state_tick) >= CFG_TIMEOUT) {
                /* 10 s sin cambio ni S3: descartar th_edit. */
                Monitor_ChangeState(MON_MONITOR, now);
            }
            break;

        default:
            Monitor_ChangeState(MON_IDLE, now);
            break;
    }
}

mon_state_t Monitor_GetState(void) { return state; }
uint8_t Monitor_GetThreshold(void) { return threshold; }
uint8_t Monitor_GetEdit(void) { return threshold_edit; }
uint8_t Monitor_IsMuted(void) { return muted; }

int8_t Monitor_SetThreshold(uint8_t th)
{
    if (state == MON_CONFIG) {
        return -2;
    }
    if ((th < TH_MIN) || (th > TH_MAX)) {
        return -1;
    }
    threshold = th;
    threshold_edit = th;
    return 0;
}

int8_t Monitor_Mute(void)
{
    if (state != MON_ALARM) {
        return -1;
    }
    muted = 1U;
    return 0;
}
