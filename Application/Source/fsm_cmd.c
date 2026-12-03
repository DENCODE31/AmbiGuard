/*
 * fsm_cmd.c — analizador de comandos UART por línea.
 * Lee hasta 16 bytes por pasada con UART_RxRead; línea máxima de 32 caracteres.
 * Respuestas: OK ... o ERR ...; se encolan con UART_TxWrite, sin esperas.
 */
#include "fsm_cmd.h"
#include "app.h"
#include "app_types.h"
#include "fsm_monitor.h"
#include "fsm_display.h"
#include "uart.h"
#include "dht11.h"
#include "tim_us.h"
#include "adc.h"
#include "shield_out.h"
#include "main.h"

#include <stdio.h>
#include <string.h>

#define CMD_MAX_LEN    32U
#define CMD_PER_PASS   16U

static cmd_state_t state = CMD_IDLE;
static char line[CMD_MAX_LEN + 1U];
static uint8_t line_len = 0U;
static uint8_t log_enabled = 0U;

uint8_t Cmd_IsLogEnabled(void)
{
    return log_enabled;
}

static void Cmd_Reply(const char *text)
{
    (void)UART_TxWrite(text);
}

static const char *Cmd_StateName(mon_state_t s)
{
    switch (s) {
        case MON_IDLE:    return "IDLE";
        case MON_MONITOR: return "MON";
        case MON_ALARM:   return "ALARM";
        case MON_CONFIG:  return "CONFIG";
        default:          return "IDLE";
    }
}

static void Cmd_Execute(void)
{
    char answer[128];
    env_data_t env;
    unsigned int value;
    const char *arg;
    int8_t rc;

    line[line_len] = '\0';

    if (strcmp(line, "GET") == 0) {
        App_GetEnv(&env);
        (void)snprintf(answer, sizeof(answer),
                       "OK T=%d H=%u L=%u TH=%u ST=%s SEN=%u OLED=%u\r\n",
                       (int)env.temp_c, (unsigned int)env.hum_pct,
                       (unsigned int)env.light_pct,
                       (unsigned int)Monitor_GetThreshold(),
                       Cmd_StateName(Monitor_GetState()),
                       (unsigned int)env.sensor_ok,
                       (unsigned int)Display_IsReady());
        Cmd_Reply(answer);
        return;
    }

    if (strcmp(line, "HELP") == 0) {
        Cmd_Reply("OK HELP\r\n"
                  "GET estado sistema\r\n"
                  "SET TH n umbral 20-50\r\n"
                  "LOG ON/OFF log 1s\r\n"
                  "MUTE silencia alarma\r\n"
                  "DHT debug sensor\r\n"
                  "POT valor ADC\r\n");
        return;
    }

    if (strcmp(line, "DHT") == 0) {
        uint8_t dbg[DHT_DEBUG_SIZE];
        uint8_t psc;
        DHT11_GetDebug(dbg);
        TIM_US_GetCalibration(&psc, (uint16_t *)0);
        (void)snprintf(answer, sizeof(answer),
                       "OK DHT st=%u fail=%u idx=%u att=%u line=%u lo=%u hi=%u psc=%u b=%u,%u,%u,%u,%u\r\n",
                       (unsigned int)dbg[0], (unsigned int)dbg[7], (unsigned int)dbg[6],
                       (unsigned int)dbg[8], (unsigned int)dbg[9],
                       (unsigned int)dbg[10], (unsigned int)dbg[11],
                       (unsigned int)psc, (unsigned int)dbg[1],
                       (unsigned int)dbg[2], (unsigned int)dbg[3],
                       (unsigned int)dbg[4], (unsigned int)dbg[5]);
        Cmd_Reply(answer);
        return;
    }

    if (strcmp(line, "POT") == 0) {
        uint16_t raw = ADC_ReadPotentiometer();
        (void)snprintf(answer, sizeof(answer), "OK POT=%u\r\n", (unsigned int)raw);
        Cmd_Reply(answer);
        return;
    }

    if (strcmp(line, "BUZ ON") == 0) {
        Buzzer_On();
        Cmd_Reply("OK BUZ=1\r\n");
        return;
    }
    if (strcmp(line, "BUZ OFF") == 0) {
        Buzzer_Off();
        Cmd_Reply("OK BUZ=0\r\n");
        return;
    }

    if (strcmp(line, "BUZ DBG") == 0) {
        uint32_t moder = (GPIOB->MODER >> 6U) & 3U;
        uint32_t odr = (GPIOB->ODR >> 3U) & 1U;
        uint32_t idr = (GPIOB->IDR >> 3U) & 1U;
        (void)snprintf(answer, sizeof(answer), "OK BUZ moder=%lu odr=%lu idr=%lu\r\n",
                       (unsigned long)moder, (unsigned long)odr, (unsigned long)idr);
        Cmd_Reply(answer);
        return;
    }

    if (strncmp(line, "SET TH ", 7U) == 0) {
        arg = line + 7U;
        value = 0U;
        while ((*arg >= '0') && (*arg <= '9')) {
            value = (value * 10U) + (unsigned int)(*arg - '0');
            if (value > 255U) {
                break;
            }
            arg++;
        }
        if ((*arg != '\0') || (value == 0U) || (value > 255U)) {
            Cmd_Reply("ERR ARG\r\n");
            return;
        }
        if ((value < 20U) || (value > 50U)) {
            Cmd_Reply("ERR RANGE\r\n");
            return;
        }
        rc = Monitor_SetThreshold((uint8_t)value);
        if (rc == -2) {
            Cmd_Reply("ERR BUSY\r\n");
        } else if (rc == -1) {
            Cmd_Reply("ERR RANGE\r\n");
        } else {
            (void)snprintf(answer, sizeof(answer), "OK TH=%u\r\n", value);
            Cmd_Reply(answer);
        }
        return;
    }

    if (strcmp(line, "LOG ON") == 0) {
        log_enabled = 1U;
        Cmd_Reply("OK LOG=1\r\n");
        return;
    }

    if (strcmp(line, "LOG OFF") == 0) {
        log_enabled = 0U;
        Cmd_Reply("OK LOG=0\r\n");
        return;
    }

    if (strcmp(line, "MUTE") == 0) {
        if (Monitor_Mute() == 0) {
            Cmd_Reply("OK MUTE=1\r\n");
        } else {
            Cmd_Reply("ERR STATE\r\n");
        }
        return;
    }

    Cmd_Reply("ERR CMD\r\n");
}

void FSM_Cmd(void)
{
    uint8_t byte;
    uint8_t n;

    for (n = 0U; n < CMD_PER_PASS; n++) {
        if (UART_RxRead(&byte) == 0U) {
            break;
        }
        if (byte == '\r') {
            continue;
        }

        switch (state) {
            case CMD_IDLE:
                if (byte == '\n') {
                    break;
                }
                line[0] = (char)byte;
                line_len = 1U;
                state = CMD_COLLECT;
                break;

            case CMD_COLLECT:
                if (byte == '\n') {
                    Cmd_Execute();
                    line_len = 0U;
                    state = CMD_IDLE;
                    /* Una orden por pasada: FSM_Monitor asimila el cambio antes de la siguiente. */
                    return;
                } else if (line_len >= CMD_MAX_LEN) {
                    Cmd_Reply("ERR LEN\r\n");
                    line_len = 0U;
                    state = CMD_DISCARD;
                } else {
                    line[line_len++] = (char)byte;
                }
                break;

            case CMD_DISCARD:
                if (byte == '\n') {
                    line_len = 0U;
                    state = CMD_IDLE;
                }
                break;

            default:
                state = CMD_IDLE;
                break;
        }
    }
}
