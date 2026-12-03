#ifndef ADC_H_
#define ADC_H_

#include <stdint.h>

/* ADC1, 12 bits, conversion por sondeo. Cuatro muestras promediadas por lectura. */
void     ADC_Init(void);
uint16_t ADC_ReadLdr(void);
uint16_t ADC_ReadPotentiometer(void);

#endif /* ADC_H_ */
