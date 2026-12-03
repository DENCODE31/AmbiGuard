/*
 * dht11.c — sensor DHT11 de un hilo en PB10.
 * Capa DRV: FSM por sondeo con TIM6 a 1 MHz. Sin delays bloqueantes en el lazo.
 * Un byte del estado avanza por llamada; el lazo sigue atendiendo UART y salidas.
 */
#include "dht11.h"
#include "tim_us.h"
#include "main.h"
#include "systick.h"

#define DHT_PORT          GPIOB
#define DHT_PIN           LL_GPIO_PIN_10

#define START_LOW_US      20000U
#define START_HIGH_US     30U
#define EDGE_TIMEOUT_US   200U
#define SAMPLE_US         35U
#define COOLDOWN_MS       2500U

typedef enum {
    DHT_IDLE,
    DHT_COOLDOWN,
    DHT_START_LOW,
    DHT_START_HIGH,
    DHT_RESP_LOW,
    DHT_RESP_HIGH,
    DHT_BIT_LOW,
    DHT_BIT_HIGH,
    DHT_BIT_SAMPLE
} dht_state_t;

static dht_state_t state = DHT_IDLE;
static uint16_t start_us = 0U;
static uint32_t cooldown_tick = 0U;
static uint8_t bytes[5] = { 0U, 0U, 0U, 0U, 0U };
static uint8_t bit_index = 0U;
static uint8_t last_fail = 0U;
static uint16_t attempts = 0U;
static uint8_t last_low_us = 0U;
static uint8_t last_high_us = 0U;
static uint32_t rate_tick_prev = 0U;
static uint32_t rate_tim_prev = 0U;
static uint8_t ticks_per_ms = 0U;

static void Dht_RateSample(uint32_t ms)
{
    uint32_t tim;
    uint32_t dt;

    if (rate_tick_prev == 0U) {
        rate_tick_prev = ms;
        rate_tim_prev = TIM_US_Now();
        return;
    }

    dt = ms - rate_tick_prev;
    if (dt != 0U) {
        tim = TIM_US_Now();
        ticks_per_ms = (uint8_t)((tim - rate_tim_prev) / dt);
        rate_tim_prev = tim;
        rate_tick_prev = ms;
    }
}

static uint16_t Dht_Now(void)
{
    return (uint16_t)TIM_US_Now();
}

static uint16_t Dht_Elapsed(uint16_t now)
{
    return (uint16_t)(now - start_us);
}

static uint8_t Dht_LineHigh(void)
{
    return (LL_GPIO_IsInputPinSet(DHT_PORT, DHT_PIN) != 0U) ? 1U : 0U;
}

static void Dht_PrepareInput(void)
{
    LL_GPIO_SetPinMode(DHT_PORT, DHT_PIN, LL_GPIO_MODE_INPUT);
    LL_GPIO_SetPinPull(DHT_PORT, DHT_PIN, LL_GPIO_PULL_UP);
}

static void Dht_Begin(void)
{
    uint8_t i;

    for (i = 0U; i < 5U; i++) {
        bytes[i] = 0U;
    }
    bit_index = 0U;

    /* Start: bajo 20 ms, luego alto 30 us y suelta el bus. */
    LL_GPIO_SetPinMode(DHT_PORT, DHT_PIN, LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinOutputType(DHT_PORT, DHT_PIN, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_ResetOutputPin(DHT_PORT, DHT_PIN);
    start_us = Dht_Now();
    state = DHT_START_LOW;
}

static void Dht_Fail(void)
{
    last_fail = (uint8_t)state;
    Dht_PrepareInput();
    cooldown_tick = Get_Tick();
    state = DHT_COOLDOWN;
}

static void Dht_StoreBit(void)
{
    if (Dht_LineHigh() != 0U) {
        bytes[bit_index >> 3] |= (uint8_t)(1U << (7U - (bit_index & 7U)));
    }
    bit_index++;
}

static uint8_t Dht_Finish(uint8_t *temp, uint8_t *hum)
{
    uint16_t sum;
    uint8_t ok = 0U;

    Dht_PrepareInput();

    sum = (uint16_t)bytes[0] + (uint16_t)bytes[1] +
          (uint16_t)bytes[2] + (uint16_t)bytes[3];
    if ((bytes[4] == (uint8_t)sum) && (bytes[0] <= 100U) && (bytes[2] <= 60U)) {
        *hum = bytes[0];
        *temp = bytes[2];
        ok = 1U;
    } else {
        last_fail = 9U;   /* checksum o rango invalido */
    }

    cooldown_tick = Get_Tick();
    state = DHT_COOLDOWN;
    return ok;
}

uint8_t DHT11_IsBusy(void)
{
    return ((state == DHT_IDLE) || (state == DHT_COOLDOWN)) ? 0U : 1U;
}

void DHT11_GetDebug(uint8_t out[DHT_DEBUG_SIZE])
{
    uint8_t i;

    out[0] = (uint8_t)state;
    for (i = 0U; i < 5U; i++) {
        out[i + 1U] = bytes[i];
    }
    out[6] = bit_index;
    out[7] = last_fail;
    out[8] = (uint8_t)attempts;
    out[9] = Dht_LineHigh();
    out[10] = last_low_us;
    out[11] = last_high_us;
    out[12] = ticks_per_ms;
}

void DHT11_Init(void)
{
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);
    TIM_US_Init();
    Dht_PrepareInput();

    /* El DHT11 necesita mas de 1 s desde el encendido. */
    cooldown_tick = Get_Tick();
    state = DHT_COOLDOWN;
}

uint8_t DHT11_Process(uint8_t *temp, uint8_t *hum)
{
    uint16_t now;
    uint8_t ok = 0U;

    if ((temp == (uint8_t *)0) || (hum == (uint8_t *)0)) {
        return 0U;
    }

    now = Dht_Now();
    Dht_RateSample(Get_Tick());

    switch (state) {
        case DHT_IDLE:
            attempts++;
            Dht_Begin();
            break;

        case DHT_COOLDOWN:
            if ((uint32_t)(Get_Tick() - cooldown_tick) >= COOLDOWN_MS) {
                state = DHT_IDLE;
            }
            break;

        case DHT_START_LOW:
            if (Dht_Elapsed(now) >= START_LOW_US) {
                LL_GPIO_SetOutputPin(DHT_PORT, DHT_PIN);
                start_us = now;
                state = DHT_START_HIGH;
            }
            break;

        case DHT_START_HIGH:
            if (Dht_Elapsed(now) >= START_HIGH_US) {
                Dht_PrepareInput();
                start_us = now;
                state = DHT_RESP_LOW;
            }
            break;

        case DHT_RESP_LOW:
            if (Dht_LineHigh() == 0U) {
                start_us = now;
                state = DHT_RESP_HIGH;
            } else if (Dht_Elapsed(now) > EDGE_TIMEOUT_US) {
                Dht_Fail();
            }
            break;

        case DHT_RESP_HIGH:
            if (Dht_LineHigh() != 0U) {
                start_us = now;
                bit_index = 0U;
                state = DHT_BIT_LOW;
            } else if (Dht_Elapsed(now) > EDGE_TIMEOUT_US) {
                Dht_Fail();
            }
            break;

        case DHT_BIT_LOW:
            if (Dht_LineHigh() == 0U) {
                last_high_us = (uint8_t)Dht_Elapsed(now);
                start_us = now;
                state = DHT_BIT_HIGH;
            } else if (Dht_Elapsed(now) > EDGE_TIMEOUT_US) {
                Dht_Fail();
            }
            break;

        case DHT_BIT_HIGH:
            if (Dht_LineHigh() != 0U) {
                last_low_us = (uint8_t)Dht_Elapsed(now);
                start_us = now;
                state = DHT_BIT_SAMPLE;
            } else if (Dht_Elapsed(now) > EDGE_TIMEOUT_US) {
                Dht_Fail();
            }
            break;

        case DHT_BIT_SAMPLE:
            if (Dht_Elapsed(now) >= SAMPLE_US) {
                Dht_StoreBit();
                if (bit_index >= 40U) {
                    ok = Dht_Finish(temp, hum);
                } else {
                    state = DHT_BIT_LOW;
                }
            } else if (Dht_Elapsed(now) > EDGE_TIMEOUT_US) {
                Dht_Fail();
            }
            break;

        default:
            Dht_Fail();
            break;
    }

    return ok;
}
