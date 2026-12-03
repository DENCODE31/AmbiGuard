# Bitácora de uso de IA — Proyecto final

**Curso:** Estructuras Computacionales — UNAL 2026-2  
**Proyecto:** Estación de monitoreo ambiental con alarma  
**Autor:** Yeison Dénnir Termal Cuastumal

## Propósito

Registrar el uso de herramientas de IA durante el desarrollo, lo que se pidió, lo que se verificó y qué se atribuye a la IA. La responsabilidad técnica del diseño, implementación y sustentación es del autor.

## Entradas y salidas relevantes

| Fecha | Lo que se pidió | Salida de la IA | Verificación realizada | Decisión / atribución |
|---|---|---|---|---|
| 29 nov 2026 | Depurar DHT11: `idx=0`, sin bytes válidos | Diagnóstico de base de tiempo y sondeo; propuesta de subir reloj a 80 MHz (PLL HSI16), ajustar TIM6 PSC, habilitar salida PLLR | Compilación PlatformIO; carga por ST-Link; `GET`/`DHT` por UART en `/dev/ttyACM0`; checksum válido `61,0,24,5,90` | Aceptado tras verificación en placa. Cambio aplicado en firmware y documentado. |
| 29 nov 2026 | Verificar comandos y alarma por UART | Script de prueba serial y secuencia de comandos | Salidas reales: `SET TH 20`→`ST=ALARM`, `MUTE`→`OK MUTE=1`, `LOG ON/OFF`, `SET TH 30`→`ST=MON` | Verificado por UART; evidencia en trazas de terminal. |
| 1 dic 2026 | Integrar OLED SSD1306 al proyecto final | Adaptación de driver `ssd1306.c` a `Drivers/DRV`, I2C1 con HSI16, FSM_Display no bloqueante, `OLED` en `GET`, corrección de glyph `!` | Compilación limpia (1620 B RAM, 11268 B flash); carga; `OLED=1`; OLED muestra `TEMP/HUM`; página ALARM confirmada visualmente | Integración aceptada tras pruebas. Verificación visual completa de shield pendiente por hardware desconectado. |
| 3 dic 2026 | Cerrar entrega: revisar rúbrica y quitar la espera activa del I2C de la OLED | Bombeo de página por byte dentro de `ssd1306.c`, inversión diferida y ajuste de `FSM_Display`; informe final y README; script de eventos cercanos | Compilación limpia (1764 B RAM, 12280 B flash); revisión de que no hay `while` de I2C en el lazo; sin placa conectada para la prueba final | Cambio aceptado por diseño y compilación. La prueba P2, las capturas y la repetición del caso límite quedan pendientes en placa. |
| 3 dic 2026 | Corregir glifo `=` de la OLED visto en fotos de evidencia | Cambio de `{0x00,0x7F,0x00,0x7F,0x00}` a `{0x14,0x14,0x14,0x14,0x14}`; `MON` → `MONITOR` | La primera carga usó un `firmware.bin` desactualizado y el defecto persistió en CONFIG; se detectó buscando el glifo en el binario, se regeneró y se recargó. Fotos finales con `TH=30`, `TH=36`, `TH=50` correctas | Aceptado tras verificación visual en placa. |

## Qué se verificó siempre

- Compilación con PlatformIO (`pio run`) y ausencia de errores/warnings relevantes.
- Carga en NUCLEO-L476RG por ST-Link.
- Pruebas por UART a 115200 8N1 con comandos `GET`, `DHT`, `SET TH`, `LOG`, `MUTE`.
- Revisión de coherencia con la regla del curso: capas Core/Application/Drivers, FSM, superloop no bloqueante, sin modificar `Drivers/LIB/`.

## Límites y trabajo propio

- El autor define la arquitectura, conexiones, pruebas en placa y decisiones finales.
- Los drivers del profesor en `Drivers/LIB/` no se modifican.
- La IA no sustituye la sustentación: el autor debe explicar cada bloque, especialmente ISR UART, FSM DHT11, reloj a 80 MHz y FSM_Display.

## Evidencia pendiente de anexar

- Capturas/fotos de OLED en páginas ENV y ALARM.
- Captura de traza UART (caso normal y límite).
- Foto/video corto de LEDs, buzzer, 7 segmentos y botones con shield conectada.
- Referencia a commits del repositorio.
