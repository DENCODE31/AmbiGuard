/*
 * ssd1306.c — driver SSD1306 128x64 por I2C1 en modo sondeado.
 * Framebuffer en RAM: 1 bit por pixel, paginas horizontales.
 * I2C1 usa HSI16, asi el timing de 100 kHz no depende del PLL del sistema.
 */

#include "ssd1306.h"
#include "main.h"
#include "stm32l4xx_ll_i2c.h"
#include "stm32l4xx_ll_rcc.h"

/* I2C1 en PB8 (SCL) y PB9 (SDA), AF4. Cambiar aqui si usa otros pines. */
#define OLED_I2C_PORT   GPIOB
#define OLED_I2C_SCL    LL_GPIO_PIN_8
#define OLED_I2C_SDA    LL_GPIO_PIN_9
#define OLED_I2C_TIMING 0x00303D5BUL   /* 100 kHz con I2C1 = HSI16 */
#define OLED_I2C_TIMEOUT 200000U

static uint8_t framebuffer[OLED_WIDTH * OLED_HEIGHT / 8U];

/* Envio de pagina por sondeo: un byte por pasada del superloop, sin while de espera. */
typedef enum {
    OLED_PUMP_IDLE,
    OLED_PUMP_CMD_START,
    OLED_PUMP_CMD_DATA,
    OLED_PUMP_CMD_STOP,
    OLED_PUMP_DATA_START,
    OLED_PUMP_DATA_DATA,
    OLED_PUMP_DATA_STOP,
    OLED_PUMP_CTRL_START,
    OLED_PUMP_CTRL_DATA,
    OLED_PUMP_CTRL_STOP
} oled_pump_state_t;

static oled_pump_state_t pump_state = OLED_PUMP_IDLE;
static uint8_t pump_page = 0U;
static uint8_t pump_cmd[4U];
static uint8_t pump_data[OLED_WIDTH + 1U];
static uint8_t pump_idx = 0U;

/* Inversion A6/A7 diferida: OLED_SetInvert solo deja el comando pendiente. */
static uint8_t pump_ctrl[2U];
static uint8_t pump_ctrl_idx = 0U;
static uint8_t invert_cmd = 0xA6U;
static uint8_t invert_applied = 0xA6U;

typedef struct {
    char ch;
    uint8_t col[5];
} FontGlyph;

/* Tipografia 5x7: digitos, mayusculas, espacio, dos puntos, =, ! y %. */
static const FontGlyph font[] = {
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00}},
    {':', {0x00, 0x36, 0x36, 0x00, 0x00}},
    {'=', {0x14, 0x14, 0x14, 0x14, 0x14}},
    {'!', {0x00, 0x00, 0x5F, 0x00, 0x00}},
    {'%', {0x23, 0x13, 0x08, 0x64, 0x62}},
    {'0', {0x3E, 0x51, 0x49, 0x45, 0x3E}},
    {'1', {0x00, 0x42, 0x7F, 0x40, 0x00}},
    {'2', {0x42, 0x61, 0x51, 0x49, 0x46}},
    {'3', {0x21, 0x41, 0x45, 0x4B, 0x31}},
    {'4', {0x18, 0x14, 0x12, 0x7F, 0x10}},
    {'5', {0x27, 0x45, 0x45, 0x45, 0x39}},
    {'6', {0x3C, 0x4A, 0x49, 0x49, 0x30}},
    {'7', {0x01, 0x71, 0x09, 0x05, 0x03}},
    {'8', {0x36, 0x49, 0x49, 0x49, 0x36}},
    {'9', {0x06, 0x49, 0x49, 0x29, 0x1E}},
    {'A', {0x7E, 0x11, 0x11, 0x11, 0x7E}},
    {'B', {0x7F, 0x49, 0x49, 0x49, 0x36}},
    {'C', {0x3E, 0x41, 0x41, 0x41, 0x22}},
    {'D', {0x7F, 0x41, 0x41, 0x22, 0x1C}},
    {'E', {0x7F, 0x49, 0x49, 0x49, 0x41}},
    {'F', {0x7F, 0x09, 0x09, 0x01, 0x01}},
    {'G', {0x3E, 0x41, 0x49, 0x49, 0x7A}},
    {'H', {0x7F, 0x08, 0x08, 0x08, 0x7F}},
    {'I', {0x00, 0x41, 0x7F, 0x41, 0x00}},
    {'J', {0x20, 0x40, 0x41, 0x3F, 0x01}},
    {'K', {0x7F, 0x08, 0x14, 0x22, 0x41}},
    {'L', {0x7F, 0x40, 0x40, 0x40, 0x40}},
    {'M', {0x7F, 0x02, 0x0C, 0x02, 0x7F}},
    {'N', {0x7F, 0x04, 0x08, 0x10, 0x7F}},
    {'O', {0x3E, 0x41, 0x41, 0x41, 0x3E}},
    {'P', {0x7F, 0x09, 0x09, 0x09, 0x06}},
    {'Q', {0x3E, 0x41, 0x51, 0x21, 0x5E}},
    {'R', {0x7F, 0x09, 0x19, 0x29, 0x46}},
    {'S', {0x46, 0x49, 0x49, 0x49, 0x31}},
    {'T', {0x01, 0x01, 0x7F, 0x01, 0x01}},
    {'U', {0x3F, 0x40, 0x40, 0x40, 0x3F}},
    {'V', {0x1F, 0x20, 0x40, 0x20, 0x1F}},
    {'W', {0x3F, 0x40, 0x38, 0x40, 0x3F}},
    {'X', {0x63, 0x14, 0x08, 0x14, 0x63}},
    {'Y', {0x03, 0x04, 0x78, 0x04, 0x03}},
    {'Z', {0x61, 0x51, 0x49, 0x45, 0x43}}
};

static const uint8_t *OLED_Glyph(char ch)
{
    uint32_t i;
    for (i = 0U; i < sizeof(font) / sizeof(font[0]); ++i) {
        if (font[i].ch == ch) return font[i].col;
    }
    return font[0].col;
}

static uint8_t I2C_WaitTx(void)
{
    uint32_t timeout = OLED_I2C_TIMEOUT;
    while (!LL_I2C_IsActiveFlag_TXIS(I2C1)) {
        if (LL_I2C_IsActiveFlag_NACK(I2C1)) {
            LL_I2C_ClearFlag_NACK(I2C1);
            return 0U;
        }
        if (--timeout == 0U) return 0U;
    }
    return 1U;
}

/* START de escritura: SADD en bits 7:1, NBYTES, AUTOEND y START. */
static void I2C_StartWrite(uint32_t nbytes)
{
    I2C1->CR2 = ((OLED_I2C_ADDR << 1) & I2C_CR2_SADD) |
                ((nbytes << I2C_CR2_NBYTES_Pos) & I2C_CR2_NBYTES) |
                I2C_CR2_AUTOEND | I2C_CR2_START;
}

/* En L4 la direccion va en CR2 (LL_I2C_HandleTransfer), no en TXDR. */
static uint8_t I2C_Write(uint8_t control, const uint8_t *data, uint32_t len)
{
    uint32_t timeout;
    uint32_t total = len + 1U;
    uint32_t i;

    if (total > 255U) return 0U;

    if (LL_I2C_IsActiveFlag_NACK(I2C1)) LL_I2C_ClearFlag_NACK(I2C1);

    timeout = OLED_I2C_TIMEOUT;
    while (LL_I2C_IsActiveFlag_BUSY(I2C1)) {
        if (--timeout == 0U) return 0U;
    }

    I2C_StartWrite(total);

    if (!I2C_WaitTx()) return 0U;
    LL_I2C_TransmitData8(I2C1, control);

    for (i = 0U; i < len; ++i) {
        if (!I2C_WaitTx()) return 0U;
        LL_I2C_TransmitData8(I2C1, data[i]);
    }

    /* AUTOEND genera STOP automaticamente tras NBYTES bytes. */
    timeout = OLED_I2C_TIMEOUT;
    while (!LL_I2C_IsActiveFlag_STOP(I2C1)) {
        if (LL_I2C_IsActiveFlag_NACK(I2C1)) {
            LL_I2C_ClearFlag_NACK(I2C1);
            if (LL_I2C_IsActiveFlag_STOP(I2C1)) LL_I2C_ClearFlag_STOP(I2C1);
            return 0U;
        }
        if (--timeout == 0U) return 0U;
    }
    LL_I2C_ClearFlag_STOP(I2C1);
    return 1U;
}

static uint8_t OLED_Probe(void)
{
    uint32_t timeout = OLED_I2C_TIMEOUT;

    while (LL_I2C_IsActiveFlag_BUSY(I2C1)) {
        if (--timeout == 0U) return 0U;
    }

    /* NBYTES=0 + AUTOEND: STOP automatico tras el ACK de direccion. */
    I2C_StartWrite(0U);

    timeout = OLED_I2C_TIMEOUT;
    while (!LL_I2C_IsActiveFlag_STOP(I2C1) && !LL_I2C_IsActiveFlag_NACK(I2C1)) {
        if (--timeout == 0U) return 0U;
    }
    if (LL_I2C_IsActiveFlag_NACK(I2C1)) {
        LL_I2C_ClearFlag_NACK(I2C1);
        if (LL_I2C_IsActiveFlag_STOP(I2C1)) LL_I2C_ClearFlag_STOP(I2C1);
        return 0U;
    }
    LL_I2C_ClearFlag_STOP(I2C1);
    return 1U;
}

static uint8_t OLED_WriteCommand(uint8_t command)
{
    return I2C_Write(0x00U, &command, 1U);
}

uint8_t OLED_Init(void)
{
    static const uint8_t init_sequence[][2] = {
        {0xAE, 0xFF}, {0xD5, 0x80}, {0xA8, 0x3F}, {0xD3, 0x00},
        {0x40, 0xFF}, {0x8D, 0x14}, {0x20, 0x02}, {0xA1, 0xFF},
        {0xC8, 0xFF}, {0xDA, 0x12}, {0x81, 0xCF}, {0xD9, 0xF1},
        {0xDB, 0x40}, {0xA4, 0xFF}, {0xA6, 0xFF}, {0xAF, 0xFF}
    };
    uint32_t i;

    /* Habilita relojes, selecciona HSI16 y configura PB8/PB9 en AF4. */
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOB);
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_I2C1);
    LL_RCC_SetI2CClockSource(LL_RCC_I2C1_CLKSOURCE_HSI);

    LL_GPIO_SetPinMode(OLED_I2C_PORT, OLED_I2C_SCL, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetPinMode(OLED_I2C_PORT, OLED_I2C_SDA, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetAFPin_8_15(OLED_I2C_PORT, OLED_I2C_SCL, LL_GPIO_AF_4);
    LL_GPIO_SetAFPin_8_15(OLED_I2C_PORT, OLED_I2C_SDA, LL_GPIO_AF_4);
    LL_GPIO_SetPinOutputType(OLED_I2C_PORT, OLED_I2C_SCL, LL_GPIO_OUTPUT_OPENDRAIN);
    LL_GPIO_SetPinOutputType(OLED_I2C_PORT, OLED_I2C_SDA, LL_GPIO_OUTPUT_OPENDRAIN);
    LL_GPIO_SetPinPull(OLED_I2C_PORT, OLED_I2C_SCL, LL_GPIO_PULL_UP);
    LL_GPIO_SetPinPull(OLED_I2C_PORT, OLED_I2C_SDA, LL_GPIO_PULL_UP);
    LL_GPIO_SetPinSpeed(OLED_I2C_PORT, OLED_I2C_SCL, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinSpeed(OLED_I2C_PORT, OLED_I2C_SDA, LL_GPIO_SPEED_FREQ_HIGH);

    LL_I2C_Disable(I2C1);
    LL_I2C_SetTiming(I2C1, OLED_I2C_TIMING);
    LL_I2C_AcknowledgeNextData(I2C1, LL_I2C_ACK);
    LL_I2C_Enable(I2C1);

    if (!OLED_Probe()) return 0U;

    for (i = 0U; i < sizeof(init_sequence) / sizeof(init_sequence[0]); ++i) {
        if (!OLED_WriteCommand(init_sequence[i][0])) return 0U;
        if (init_sequence[i][1] != 0xFFU &&
            !OLED_WriteCommand(init_sequence[i][1])) return 0U;
    }

    OLED_Clear();
    OLED_Update();
    return 1U;
}

/* Arranque usado solo por OLED_Init(), antes de entrar al superloop. */
static void OLED_PageBlocking(uint8_t page)
{
    const uint8_t setup[3] = {
        (uint8_t)(0xB0U | page),  /* pagina */
        0x00U,                    /* columna baja */
        0x10U                     /* columna alta */
    };

    if (page >= (OLED_HEIGHT / 8U)) return;

    /* Modo pagina: funciona en SSD1306 y tambien en modulos SH1106. */
    if (!I2C_Write(0x00U, setup, 3U)) return;
    (void)I2C_Write(0x40U, &framebuffer[(uint32_t)page * OLED_WIDTH],
                    OLED_WIDTH);
}

static void OLED_PumpAbort(void)
{
    if (LL_I2C_IsActiveFlag_NACK(I2C1)) {
        LL_I2C_ClearFlag_NACK(I2C1);
    }
    if (LL_I2C_IsActiveFlag_STOP(I2C1)) {
        LL_I2C_ClearFlag_STOP(I2C1);
    }
    /* Si fallo una transferencia, no reintentar el comando de inversion sin fin. */
    invert_applied = invert_cmd;
    pump_state = OLED_PUMP_IDLE;
}

/*
 * Maquina de envio: la FSM llama en cada pasada. Cada llamada escribe a lo sumo
 * un byte en TXDR. TXIS y STOP se consultan con if; ningun while detiene el lazo.
 */
static void OLED_PumpStep(void)
{
    if (LL_I2C_IsActiveFlag_NACK(I2C1)) {
        OLED_PumpAbort();
        return;
    }

    switch (pump_state) {
        case OLED_PUMP_CMD_START:
            if (LL_I2C_IsActiveFlag_BUSY(I2C1)) break;
            I2C_StartWrite(4U);
            pump_idx = 0U;
            pump_state = OLED_PUMP_CMD_DATA;
            /* TXIS ya puede estar listo en esta misma pasada. */
        case OLED_PUMP_CMD_DATA:
            if (LL_I2C_IsActiveFlag_TXIS(I2C1)) {
                LL_I2C_TransmitData8(I2C1, pump_cmd[pump_idx]);
                ++pump_idx;
                if (pump_idx == 4U) pump_state = OLED_PUMP_CMD_STOP;
            }
            break;

        case OLED_PUMP_CMD_STOP:
            if (LL_I2C_IsActiveFlag_STOP(I2C1)) {
                LL_I2C_ClearFlag_STOP(I2C1);
                pump_state = OLED_PUMP_DATA_START;
            }
            break;

        case OLED_PUMP_DATA_START:
            if (LL_I2C_IsActiveFlag_BUSY(I2C1)) break;
            I2C_StartWrite(OLED_WIDTH + 1U);
            pump_idx = 0U;
            pump_state = OLED_PUMP_DATA_DATA;
            /* TXIS ya puede estar listo en esta misma pasada. */
        case OLED_PUMP_DATA_DATA:
            if (LL_I2C_IsActiveFlag_TXIS(I2C1)) {
                LL_I2C_TransmitData8(I2C1, pump_data[pump_idx]);
                ++pump_idx;
                if (pump_idx == (OLED_WIDTH + 1U)) pump_state = OLED_PUMP_DATA_STOP;
            }
            break;

        case OLED_PUMP_DATA_STOP:
            if (LL_I2C_IsActiveFlag_STOP(I2C1)) {
                LL_I2C_ClearFlag_STOP(I2C1);
                pump_state = OLED_PUMP_IDLE;
            }
            break;

        case OLED_PUMP_CTRL_START:
            if (LL_I2C_IsActiveFlag_BUSY(I2C1)) break;
            I2C_StartWrite(2U);
            pump_ctrl_idx = 0U;
            pump_state = OLED_PUMP_CTRL_DATA;
            /* TXIS ya puede estar listo en esta misma pasada. */
        case OLED_PUMP_CTRL_DATA:
            if (LL_I2C_IsActiveFlag_TXIS(I2C1)) {
                LL_I2C_TransmitData8(I2C1, pump_ctrl[pump_ctrl_idx]);
                ++pump_ctrl_idx;
                if (pump_ctrl_idx == 2U) pump_state = OLED_PUMP_CTRL_STOP;
            }
            break;

        case OLED_PUMP_CTRL_STOP:
            if (LL_I2C_IsActiveFlag_STOP(I2C1)) {
                LL_I2C_ClearFlag_STOP(I2C1);
                invert_applied = invert_cmd;
                pump_state = OLED_PUMP_IDLE;
            }
            break;

        default:
            OLED_PumpAbort();
            break;
    }
}

void OLED_Task(void)
{
    if (pump_state == OLED_PUMP_IDLE) {
        if (invert_cmd == invert_applied) return;
        pump_ctrl[0U] = 0x00U;
        pump_ctrl[1U] = invert_cmd;
        pump_ctrl_idx = 0U;
        pump_state = OLED_PUMP_CTRL_START;
    }
    if (((uint32_t)pump_state >= (uint32_t)OLED_PUMP_CTRL_START) &&
        ((uint32_t)pump_state <= (uint32_t)OLED_PUMP_CTRL_STOP)) {
        OLED_PumpStep();
    }
}

uint8_t OLED_UpdatePage(uint8_t page)
{
    if (page >= (OLED_HEIGHT / 8U)) return 1U;

    if (pump_state == OLED_PUMP_IDLE) {
        /* Deja primero el comando de inversion pendiente. */
        if (invert_cmd != invert_applied) return 0U;

        pump_page = page;
        pump_cmd[0U] = 0x00U;                  /* los tres bytes siguientes son comandos */
        pump_cmd[1U] = (uint8_t)(0xB0U | page);
        pump_cmd[2U] = 0x00U;
        pump_cmd[3U] = 0x10U;
        pump_data[0U] = 0x40U;                 /* los 128 bytes siguientes son datos */
        {
            uint32_t i;
            for (i = 0U; i < OLED_WIDTH; ++i) {
                pump_data[i + 1U] = framebuffer[(uint32_t)page * OLED_WIDTH + i];
            }
        }
        pump_idx = 0U;
        pump_state = OLED_PUMP_CMD_START;
        return 0U;
    }

    if (((uint32_t)pump_state >= (uint32_t)OLED_PUMP_CMD_START) &&
        ((uint32_t)pump_state <= (uint32_t)OLED_PUMP_DATA_STOP) &&
        (page == pump_page)) {
        OLED_PumpStep();
    }

    return (uint8_t)(pump_state == OLED_PUMP_IDLE ? 1U : 0U);
}

uint8_t OLED_IsBusy(void)
{
    return (uint8_t)(pump_state == OLED_PUMP_IDLE ? 0U : 1U);
}

void OLED_Update(void)
{
    uint8_t page;

    for (page = 0U; page < (OLED_HEIGHT / 8U); ++page) {
        OLED_PageBlocking(page);
    }
}

void OLED_Fill(uint8_t pattern)
{
    uint32_t i;
    for (i = 0U; i < sizeof(framebuffer); ++i) framebuffer[i] = pattern;
}

void OLED_Clear(void)
{
    OLED_Fill(0x00U);
}

void OLED_SetInvert(uint8_t invert)
{
    /* No transmite: deja el comando para que OLED_Task() lo bombee. */
    invert_cmd = (invert != 0U) ? 0xA7U : 0xA6U;
}

void OLED_DrawPixel(uint8_t x, uint8_t y, uint8_t on)
{
    uint32_t index;
    if (x >= OLED_WIDTH || y >= OLED_HEIGHT) return;

    index = (uint32_t)(y / 8U) * OLED_WIDTH + x;
    if (on) framebuffer[index] |= (uint8_t)(1U << (y % 8U));
    else framebuffer[index] &= (uint8_t)~(1U << (y % 8U));
}

void OLED_DrawLine(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t on)
{
    int16_t x = (int16_t)x0;
    int16_t y = (int16_t)y0;
    /* Bresenham necesita magnitude; el signo va solo en sx/sy. */
    const int16_t dx = (int16_t)((x1 > x0) ? (x1 - x0) : (x0 - x1));
    const int16_t dy = (int16_t)((y1 > y0) ? (y1 - y0) : (y0 - y1));
    const int16_t sx = (x0 < x1) ? 1 : -1;
    const int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = dx - dy;

    for (;;) {
        OLED_DrawPixel((uint8_t)x, (uint8_t)y, on);
        if (x == x1 && y == y1) break;
        const int16_t e2 = (int16_t)(2 * err);
        if (e2 > -dy) { err -= dy; x += sx; }
        if (e2 < dx)  { err += dx; y += sy; }
    }
}

void OLED_DrawRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on)
{
    const uint8_t x1 = (uint8_t)(x + w - 1U);
    const uint8_t y1 = (uint8_t)(y + h - 1U);
    OLED_DrawLine(x, y, x1, y, on);
    OLED_DrawLine(x1, y, x1, y1, on);
    OLED_DrawLine(x1, y1, x, y1, on);
    OLED_DrawLine(x, y1, x, y, on);
}

void OLED_DrawText(uint8_t x, uint8_t y, const char *text)
{
    uint8_t cursor = x;
    while (*text) {
        const uint8_t *glyph = OLED_Glyph(*text);
        uint8_t col;
        for (col = 0U; col < 5U; ++col) {
            uint8_t row;
            for (row = 0U; row < 7U; ++row) {
                if (glyph[col] & (1U << row)) {
                    OLED_DrawPixel((uint8_t)(cursor + col), (uint8_t)(y + row), 1U);
                }
            }
        }
        cursor = (uint8_t)(cursor + 6U);
        ++text;
    }
}

/* Texto 5x7 escalado 2x: 12 px por caracter, 14 px de alto. */
void OLED_DrawText2x(uint8_t x, uint8_t y, const char *text)
{
    uint8_t cursor = x;

    while (*text) {
        const uint8_t *glyph = OLED_Glyph(*text);
        uint8_t col;
        for (col = 0U; col < 5U; ++col) {
            uint8_t row;
            for (row = 0U; row < 7U; ++row) {
                if ((glyph[col] & (1U << row)) != 0U) {
                    OLED_DrawPixel((uint8_t)(cursor + (uint8_t)(col * 2U)),
                                   (uint8_t)(y + (uint8_t)(row * 2U)), 1U);
                    OLED_DrawPixel((uint8_t)(cursor + (uint8_t)(col * 2U) + 1U),
                                   (uint8_t)(y + (uint8_t)(row * 2U)), 1U);
                    OLED_DrawPixel((uint8_t)(cursor + (uint8_t)(col * 2U)),
                                   (uint8_t)(y + (uint8_t)(row * 2U) + 1U), 1U);
                    OLED_DrawPixel((uint8_t)(cursor + (uint8_t)(col * 2U) + 1U),
                                   (uint8_t)(y + (uint8_t)(row * 2U) + 1U), 1U);
                }
            }
        }
        cursor = (uint8_t)(cursor + 12U);
        ++text;
    }
}
