#ifndef FSM_DISPLAY_H_
#define FSM_DISPLAY_H_

#include <stdint.h>

/* Inicia la secuencia de arranque de la OLED sin bloquear el superloop. */
void FSM_Display_Init(void);

/* Una pasada por vuelta: página, botón S1 y transmisión de una fila I2C. */
void FSM_Display(void);

/* 1 cuando el SSD1306 respondió y la pantalla está operativa. */
uint8_t Display_IsReady(void);

#endif /* FSM_DISPLAY_H_ */
