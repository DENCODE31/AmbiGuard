/*
 * uart.c — USART2 a 115200 8N1 para el proyecto final.
 * Capa DRV: RX con ISR mínima y buffer circular; TX por sondeo en UART_TxPump.
 * Cero esperas activas: nunca usar while (!TXE). Ver docs/GUIA_FASE2.md.
 */
#include "uart.h"
#include "main.h"
#include "stm32l4xx_ll_usart.h"

#define RX_MASK (UART_RX_SIZE - 1U)
#define TX_MASK (UART_TX_SIZE - 1U)

/* La ISR escribe rx_head y el lazo lee rx_tail: ambos deben ser volatile. */
static volatile uint8_t rx_buffer[UART_RX_SIZE];
static volatile uint16_t rx_head = 0U;
static volatile uint16_t rx_tail = 0U;
static volatile uint16_t rx_overflow = 0U;

/* TX lo maneja solo el lazo: UART_TxWrite encola y UART_TxPump desencola. */
static volatile uint8_t tx_buffer[UART_TX_SIZE];
static volatile uint16_t tx_head = 0U;
static volatile uint16_t tx_tail = 0U;

void UART_Init(void)
{
    /* Relojes: USART2 en APB1 y GPIOA en AHB2. */
    LL_APB1_GRP1_EnableClock(LL_APB1_GRP1_PERIPH_USART2);
    LL_AHB2_GRP1_EnableClock(LL_AHB2_GRP1_PERIPH_GPIOA);

    /* PA2 = TX y PA3 = RX, ambos en AF7 y push-pull. */
    LL_GPIO_SetPinMode(GPIOA, LL_GPIO_PIN_2, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetAFPin_0_7(GPIOA, LL_GPIO_PIN_2, LL_GPIO_AF_7);
    LL_GPIO_SetPinOutputType(GPIOA, LL_GPIO_PIN_2, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinMode(GPIOA, LL_GPIO_PIN_3, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetAFPin_0_7(GPIOA, LL_GPIO_PIN_3, LL_GPIO_AF_7);
    LL_GPIO_SetPinOutputType(GPIOA, LL_GPIO_PIN_3, LL_GPIO_OUTPUT_PUSHPULL);

    /* 115200 8N1, oversampling 16 desde PCLK1 = SystemCoreClock = 80 MHz. */
    LL_USART_SetBaudRate(USART2, SystemCoreClock, LL_USART_OVERSAMPLING_16, 115200U);
    LL_USART_SetDataWidth(USART2, LL_USART_DATAWIDTH_8B);
    LL_USART_SetStopBitsLength(USART2, LL_USART_STOPBITS_1);
    LL_USART_SetParity(USART2, LL_USART_PARITY_NONE);
    LL_USART_SetTransferDirection(USART2, LL_USART_DIRECTION_TX_RX);
    LL_USART_SetOverSampling(USART2, LL_USART_OVERSAMPLING_16);
    LL_USART_ConfigAsyncMode(USART2);

    /* Solo RX por interrupcion; TX se bombea por sondeo en el lazo. */
    LL_USART_EnableIT_RXNE(USART2);
    NVIC_SetPriority(USART2_IRQn, 0U);
    NVIC_EnableIRQ(USART2_IRQn);
    LL_USART_Enable(USART2);
}

uint8_t UART_RxRead(uint8_t *b)
{
    if (b == (uint8_t *)0) {
        return 0U;
    }
    if (rx_head == rx_tail) {
        return 0U;
    }

    *b = rx_buffer[rx_tail];
    rx_tail = (uint16_t)((rx_tail + 1U) & RX_MASK);
    return 1U;
}

uint8_t UART_TxWrite(const char *s)
{
    uint16_t len = 0U;
    uint16_t used;
    uint16_t i;

    if (s == (const char *)0) {
        return 0U;
    }
    while (s[len] != '\0') {
        if (len >= UART_TX_SIZE) {
            return 0U;
        }
        len++;
    }
    if (len == 0U) {
        return 1U;
    }

    /* Comprobar espacio antes de copiar: nunca dejar mensajes a medias. */
    used = (uint16_t)((tx_head - tx_tail) & TX_MASK);
    if ((uint16_t)(len + used) > (UART_TX_SIZE - 1U)) {
        return 0U;
    }

    for (i = 0U; i < len; i++) {
        tx_buffer[tx_head] = (uint8_t)s[i];
        tx_head = (uint16_t)((tx_head + 1U) & TX_MASK);
    }
    return 1U;
}

void UART_TxPump(void)
{
    /* TXE es un flag: consultarlo no bloquea el lazo. */
    while ((tx_head != tx_tail) && LL_USART_IsActiveFlag_TXE(USART2)) {
        LL_USART_TransmitData8(USART2, tx_buffer[tx_tail]);
        tx_tail = (uint16_t)((tx_tail + 1U) & TX_MASK);
    }
}

void USART2_IRQHandler(void)
{
    uint8_t byte;
    uint16_t next;

    if (LL_USART_IsActiveFlag_RXNE(USART2)) {
        /* Leer RDR limpia RXNE y evita una IRQ repetida. Sin eco aqui. */
        byte = LL_USART_ReceiveData8(USART2);
        next = (uint16_t)((rx_head + 1U) & RX_MASK);
        if (next != rx_tail) {
            rx_buffer[rx_head] = byte;
            rx_head = next;
        } else {
            rx_overflow++;
        }
    }
}
