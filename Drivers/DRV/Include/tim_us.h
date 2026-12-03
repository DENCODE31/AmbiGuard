#ifndef TIM_US_H_
#define TIM_US_H_

#include <stdint.h>

/* TIM6 a 1 MHz: contador libre de 16 bits para medir microsegundos por sondeo. */
void     TIM_US_Init(void);
uint32_t TIM_US_Now(void);
void     TIM_US_GetCalibration(uint8_t *prescaler, uint16_t *cal_ticks);

#endif /* TIM_US_H_ */
