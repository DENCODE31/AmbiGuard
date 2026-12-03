#ifndef DHT11_H_
#define DHT11_H_

#include <stdint.h>

/* DHT11 de un hilo en PB10. Lectura por FSM no bloqueante con TIM6 a 1 MHz. */
void    DHT11_Init(void);
uint8_t DHT11_Process(uint8_t *temp, uint8_t *hum);

/* Devuelve 1 cuando hay trama nueva valida; 0 en las demas pasadas. */

/* 1 mientras el sensor esta midiendo; la OLED no debe transferir en ese tiempo. */
uint8_t DHT11_IsBusy(void);

/* Depuracion: [0]=estado, [1..5]=bytes, [6]=bit, [7]=ultimo fallo,
 * [8]=intentos, [9]=linea en reposo, [10]=pulso bajo, [11]=pulso alto,
 * [12]=ticks TIM6 por ms. */
#define DHT_DEBUG_SIZE 13U
void DHT11_GetDebug(uint8_t out[DHT_DEBUG_SIZE]);

#endif /* DHT11_H_ */
