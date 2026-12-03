#ifndef UART_H_
#define UART_H_

#include <stdint.h>

#define UART_RX_SIZE 128U
#define UART_TX_SIZE 128U

void    UART_Init(void);
uint8_t UART_RxRead(uint8_t *b);
uint8_t UART_TxWrite(const char *s);
void    UART_TxPump(void);
void    USART2_IRQHandler(void);

#endif /* UART_H_ */
