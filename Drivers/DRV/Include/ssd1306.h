/*
 * ssd1306.h
 *
 * Contrato publico del driver OLED SSD1306 I2C.
 */

#ifndef SSD1306_H_
#define SSD1306_H_

#include <stdint.h>

#define OLED_WIDTH      128U
#define OLED_HEIGHT     64U
#define OLED_I2C_ADDR   0x3CU   /* 0x3D si el pin SA0 esta en alto */

uint8_t OLED_Init(void);
void OLED_Clear(void);
void OLED_Fill(uint8_t pattern);
void OLED_DrawPixel(uint8_t x, uint8_t y, uint8_t on);
void OLED_DrawLine(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1, uint8_t on);
void OLED_DrawRect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t on);
void OLED_DrawText(uint8_t x, uint8_t y, const char *text);
void OLED_DrawText2x(uint8_t x, uint8_t y, const char *text);
/* 1 = pagina enviada, 0 = envio en curso. Nunca espera activa. */
uint8_t OLED_UpdatePage(uint8_t page);
/* Bombea comandos pendientes (inversion) sin bloquear. Llamar en cada pasada. */
void OLED_Task(void);
uint8_t OLED_IsBusy(void);
void OLED_Update(void);
void OLED_SetInvert(uint8_t invert);

#endif /* SSD1306_H_ */
