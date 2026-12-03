/*
 * fsm_display.c — páginas de la OLED del proyecto final.
 * Capa Application: decide qué se muestra y envía una fila I2C por pasada.
 * No transmite mientras el DHT11 está midiendo, para no perder sus pulsos.
 */
#include "fsm_display.h"
#include "app.h"
#include "app_types.h"
#include "fsm_cmd.h"
#include "fsm_monitor.h"
#include "dht11.h"
#include "systick.h"
#include "ssd1306.h"

#include <stdio.h>

#define OLED_BOOT_MS      100U
#define OLED_PAGE_GAP_MS  2U
#define OLED_REFRESH_MS   500U
#define ALARM_INVERT_MS   200U
#define OLED_PAGES        8U

typedef enum {
    DSP_BOOT_WAIT,
    DSP_BOOT_INIT,
    DSP_RUN,
    DSP_FAIL
} boot_state_t;

static boot_state_t boot = DSP_BOOT_WAIT;
static uint32_t boot_tick = 0U;
static uint32_t page_tick = 0U;
static uint32_t refresh_tick = 0U;
static uint32_t invert_tick = 0U;

static dsp_state_t page = DSP_ENV;
static dsp_state_t shown = DSP_ENV;
static uint8_t ready = 0U;
static uint8_t dirty = 1U;
static uint8_t next_page = 0U;
static uint8_t inverted = 0U;

static dsp_state_t Display_Target(mon_state_t mon)
{
    if (mon == MON_CONFIG) {
        return DSP_CONFIG;
    }
    if (mon == MON_ALARM) {
        return DSP_ALARM;
    }
    return page;
}

static void Display_Draw(dsp_state_t target)
{
    env_data_t env;
    const char *st;
    char line[32];
    uint16_t bar;

    App_GetEnv(&env);
    OLED_Clear();

    switch (target) {
        case DSP_ENV:
            (void)snprintf(line, sizeof(line), "TEMP %d C", (int)env.temp_c);
            OLED_DrawText2x(6U, 8U, line);
            (void)snprintf(line, sizeof(line), "HUM %u %%",
                           (unsigned int)env.hum_pct);
            OLED_DrawText2x(6U, 32U, line);
            break;

        case DSP_LIGHT:
            (void)snprintf(line, sizeof(line), "LUZ %u %%",
                           (unsigned int)env.light_pct);
            OLED_DrawText2x(6U, 8U, line);
            OLED_DrawRect(8U, 40U, 112U, 16U, 1U);
            bar = (uint16_t)(((uint32_t)env.light_pct * 108U) / 100U);
            if (bar > 108U) {
                bar = 108U;
            }
            for (uint16_t x = 10U; x < (uint16_t)(10U + bar); ++x) {
                OLED_DrawLine(x, 42U, x, 54U, 1U);
            }
            break;

        case DSP_STATUS:
            switch (Monitor_GetState()) {
                case MON_IDLE:    st = "IDLE";   break;
                case MON_MONITOR: st = "MONITOR"; break;
                case MON_ALARM:   st = "ALARM";  break;
                case MON_CONFIG:  st = "CONFIG"; break;
                default:          st = "IDLE";   break;
            }
            OLED_DrawText2x(6U, 8U, st);
            (void)snprintf(line, sizeof(line), "TH=%u SEN=%u",
                           (unsigned int)Monitor_GetThreshold(),
                           (unsigned int)env.sensor_ok);
            OLED_DrawText(6U, 30U, line);
            (void)snprintf(line, sizeof(line), "L=%u LOG=%u",
                           (unsigned int)env.light_pct,
                           (unsigned int)Cmd_IsLogEnabled());
            OLED_DrawText(6U, 42U, line);
            break;

        case DSP_CONFIG:
            OLED_DrawText2x(6U, 8U, "CONFIG");
            (void)snprintf(line, sizeof(line), "TH=%u",
                           (unsigned int)Monitor_GetEdit());
            OLED_DrawText2x(6U, 32U, line);
            OLED_DrawText(6U, 52U, "S3 GUARDAR");
            break;

        case DSP_ALARM:
            OLED_DrawText2x(6U, 8U, "ALARMA!");
            (void)snprintf(line, sizeof(line), "T=%d TH=%u",
                           (int)env.temp_c,
                           (unsigned int)Monitor_GetThreshold());
            OLED_DrawText2x(4U, 32U, line);
            break;

        default:
            break;
    }
}

void FSM_Display_Init(void)
{
    boot = DSP_BOOT_WAIT;
    boot_tick = Get_Tick();
    page_tick = boot_tick;
    refresh_tick = boot_tick;
    invert_tick = boot_tick;
    page = DSP_ENV;
    shown = DSP_ENV;
    ready = 0U;
    dirty = 1U;
    next_page = 0U;
    inverted = 0U;
}

void FSM_Display(void)
{
    buttons_t btn;
    dsp_state_t target;
    uint32_t now;

    now = Get_Tick();

    if (boot == DSP_BOOT_WAIT) {
        if ((now - boot_tick) < OLED_BOOT_MS) {
            return;
        }
        boot = DSP_BOOT_INIT;
    }

    if (boot == DSP_BOOT_INIT) {
        ready = OLED_Init();
        boot = (ready != 0U) ? DSP_RUN : DSP_FAIL;
        refresh_tick = now;
        page_tick = now;
        invert_tick = now;
        return;
    }

    if (boot != DSP_RUN) {
        return;
    }

    /* Bombea el comando de inversion pendiente; no toca la pagina en curso. */
    OLED_Task();

    target = Display_Target(Monitor_GetState());

    /* S1 solo cambia de página en MONITOR; CONFIG y ALARM imponen la suya. */
    App_PeekButtons(&btn);
    if (btn.s1 != 0U) {
        if (Monitor_GetState() == MON_MONITOR) {
            switch (page) {
                case DSP_ENV:    page = DSP_LIGHT;  break;
                case DSP_LIGHT:  page = DSP_STATUS; break;
                default:         page = DSP_ENV;    break;
            }
            dirty = 1U;
        }
        App_ConsumeS1();
    }

    if (target != shown) {
        if ((shown == DSP_ALARM) && (inverted != 0U)) {
            OLED_SetInvert(0U);
            inverted = 0U;
        }
        shown = target;
        dirty = 1U;
    }

    if (target == DSP_ALARM) {
        if ((now - invert_tick) >= ALARM_INVERT_MS) {
            invert_tick = now;
            inverted = (uint8_t)(inverted == 0U ? 1U : 0U);
            OLED_SetInvert(inverted);
        }
    } else if (inverted != 0U) {
        OLED_SetInvert(0U);
        inverted = 0U;
    }

    if ((now - refresh_tick) >= OLED_REFRESH_MS) {
        refresh_tick = now;
        dirty = 1U;
    }

    if ((dirty != 0U) && (next_page >= OLED_PAGES)) {
        Display_Draw(target);
        dirty = 0U;
        next_page = 0U;
        page_tick = now;
    }

    /* Un byte por pasada dentro de OLED_UpdatePage. No inicia página con el DHT11 midiendo. */
    if ((next_page < OLED_PAGES) && (DHT11_IsBusy() == 0U) &&
        ((now - page_tick) >= OLED_PAGE_GAP_MS)) {
        if (OLED_UpdatePage(next_page) != 0U) {
            ++next_page;
            page_tick = now;
        }
    }
}

uint8_t Display_IsReady(void)
{
    return ready;
}
