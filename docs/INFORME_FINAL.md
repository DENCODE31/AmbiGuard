# AmbiGuard — Estación de monitoreo ambiental con alarma

**Informe final de sustentación**

**Curso:** Estructuras Computacionales (4100901), Universidad Nacional de Colombia, 2026-2  
**Autor:** Yeison Dénnir Termal Cuastumal  
**Plataforma:** NUCLEO-L476RG + Multifunction Shield + PlatformIO (`framework = cmsis`, LL)  
**Firmware:** `Core/`, `Application/`, `Drivers/DRV/`; drivers del profesor en `Drivers/LIB/` sin modificar  
**Build de entrega:** compila limpio, **1764 B RAM** y **12280 B flash** (`pio run -e nucleo_l476rg`)

---

## 1. Propósito del sistema

**AmbiGuard** es un dispositivo autónomo de monitoreo ambiental con alarma, construido sobre una NUCLEO-L476RG y una Multifunction Shield. Mide temperatura, humedad e iluminación, muestra el estado en una OLED y en un display de siete segmentos, y genera una alarma visual/sonora cuando la temperatura supera un umbral configurable. El umbral se puede editar con el potenciómetro de la shield o por comando UART. Un PC supervisa y configura el sistema mediante comandos ASCII por USART2 y recibe un registro periódico cuando `LOG` está activo.

Salidas observables: páginas de la OLED, valor de cuatro dígitos, LEDs D1–D4, buzzer, respuestas por UART y líneas de LOG.

---

## 2. Arquitectura y periféricos

```text
Sensores                         MCU STM32L476RG                    Salidas
DHT11 (PB10, 1 hilo) ──┐   ┌────────────────────────────┐
LDR (PC1, ADC1_IN2) ───┼──▶│ Inputs_Update()            │──▶ OLED SSD1306 (I2C1 PB8/PB9)
Potenciómetro (PC0) ───┤   │  botones, ADC, DHT11 (FSM) │──▶ 7 segmentos (74HC595, bit-bang)
S1 PA1 / S2 PA4 / S3 PB0┘   ├────────────────────────────┤──▶ D1 PA5, D2 PA6, D3 PA7, D4 PB6
                            │ PSM_Process()              │──▶ Buzzer PB3 (activo en bajo)
UART PC (PA2 TX / PA3 RX)──▶│  FSM_Monitor → FSM_Cmd     │──▶ UART replies y LOG
                            │  → FSM_Display             │
                            ├────────────────────────────┤
                            │ Outputs_Update()           │
                            │  LEDs, alarma, 7 seg, TX   │
                            └────────────────────────────┘
                                   superloop en main.c
```

**Capas.** `Core/Source/main.c` posee el reloj, el tick y el superloop. `Application/` contiene `app.c` (estado publicado y cableado) y tres FSM: `fsm_monitor.c` (estado del sistema y umbral), `fsm_cmd.c` (protocolo UART) y `fsm_display.c` (páginas y envío de la OLED). `Drivers/DRV/` contiene los drivers nuevos: `uart.c`, `adc.c`, `dht11.c`, `tim_us.c`, `ssd1306.c` y `shield_out.c`. `Drivers/LIB/` contiene `systick.c`, `mf_shield.c` y `keypad.c` del profesor; solo se llama a su API pública.

| Periférico del MCU | Uso concreto | Configuración |
|---|---|---|
| SysTick | Base de tiempo de 1 ms para `Get_Tick()` | `LL_Init1msTick(80000000U)` en `main.c:50` |
| GPIOA, GPIOB, GPIOC | Botones, LEDs, buzzer, bus del 74HC595, DHT11, ADC | LL GPIO, sin HAL |
| ADC1 | LDR en PC1 (`IN2`) y potenciómetro en PC0 (`IN1`) | 12 bits, cuatro muestras promediadas |
| USART2 | Comandos y LOG a 115200 8N1 en PA2/PA3 | RX por ISR con buffer circular de 128 B; TX por sondeo |
| I2C1 | OLED SSD1306 128×64 en PB8/PB9 | Maestro 100 kHz desde HSI16 |
| TIM6 | Base de 1 µs para medir los pulsos del DHT11 | Contador libre, PSC = 79 a 80 MHz |
| NVIC | `USART2_IRQn` con prioridad 0 | ISR mínima: solo encola un byte, sin eco |
| PLL / FLASH | Reloj del sistema a 80 MHz desde HSI16 | 4 wait states y prefetch antes de subir |

Dispositivos externos: DHT11, módulo LDR, potenciómetro, OLED SSD1306 y los registros 74HC595 de la shield. El teclado 4×4 no se usa.

### Configuración del ADC y frecuencia de muestreo

Se configura en `ADC_Init()` (`Drivers/DRV/Source/adc.c`). Dos canales comparten un único ADC1: potenciómetro en PC0 (`IN1`) y LDR en PC1 (`IN2`).

| Parámetro | Valor | Justificación |
|---|---|---|
| Instancia | ADC1 | Un solo ADC basta para dos canales lentos |
| Reloj | `SYNC_PCLK_DIV2`: 40 MHz con HCLK a 80 MHz | Dentro del límite del ADC del STM32L4 |
| Resolución | 12 bits (0–4095), unos 0,8 mV por cuenta a 3,3 V | Resolución máxima; sobra para un umbral en grados |
| Disparo y modo | Por software, conversión única (`SINGLE`) | Se convierte solo cuando la aplicación lo pide; sin interrupciones ni DMA |
| Secuencia | Un solo rank; se cambia el canal antes de cada lectura | Evita detener el ADC al alternar entre PC0 y PC1 |
| Tiempo de muestreo | 47,5 ciclos en ambos canales | Compromiso estándar para fuentes de impedancia media (potenciómetro, divisor del LDR) |
| Promedio | 4 muestras por lectura | Reduce el ruido sin añadir latencia apreciable |
| Overrun | Se sobrescribe el dato | Se lee siempre el último valor |
| Calibración | Un solo extremo: regulador interno, espera de estabilización, `StartCalibration` y espera de `ADRDY` | Obligatoria antes de habilitar el ADC; ocurre solo en el arranque |
| Espera de fin de conversión | Sondeo de `EOC` con tope de 100000 intentos | Nunca queda colgado si el ADC falla; devuelve 0 |

**Frecuencia de muestreo de la aplicación.** `Inputs_Update()` lee el LDR cada 100 ms (`app.c`, 100 U) y, en CONFIG, `FSM_Monitor` lee el potenciómetro cada 100 ms (`CFG_ADC_MS` en `fsm_monitor.c`). La frecuencia efectiva es de **10 Hz por canal**. Una conversión dura unos 60 ciclos (47,5 de muestreo + 12,5 de conversión), es decir 1,5 µs a 40 MHz; con cuatro muestras, unos 6 µs por lectura, despreciables frente a los 100 ms.

**Cómo cambiarla.** Bajar o subir el periodo en `app.c` (LDR) o en `CFG_ADC_MS` (potenciómetro); para cambiar el tiempo de adquisición, usar `LL_ADC_SetChannelSamplingTime`. Con un periodo más corto hay que comprobar que no afecte al DHT11 ni a la OLED.

**Nota sobre el potenciómetro.** Por la resistencia de sus extremos, el ADC no lee exactamente 0 ni 4095 (≈ 20..4091). El firmware satura (≤ 50 → 20 °C; ≥ 4045 → 50 °C) y mapea linealmente el rango útil a 20–50 °C.

---

## 3. Concurrencia sin bloqueo

El sistema **no usa RTOS**. Usa un superloop con tres funciones y FSM cooperativas. Ninguna función espera activamente dentro del lazo; todas consultan un flag o una diferencia de tiempo y regresan.

```c
for (;;) {
    Inputs_Update();
    PSM_Process();
    Outputs_Update();
}
```

| Función / FSM | Cadencia | Trabajo por pasada | Coordinación |
|---|---|---|---|
| `Inputs_Update()` | Cada pasada | Antirrebote de 30 ms, un paso de la FSM del DHT11, ADC cada 100 ms | Publica `env_data_t` con `App_SetEnv()`; bits `sensor_ok`: bit0 ADC, bit1 DHT11 válido |
| `FSM_Monitor()` | Cada pasada | Una transición como máximo | Dueña exclusiva de `mon_state_t` y del umbral; expone getters y `SetThreshold`/`Mute` |
| `FSM_Cmd()` | Cada pasada | Hasta 16 bytes del buffer RX (`CMD_PER_PASS`) y **una orden ejecutada** por pasada | Lee sin consumir eventos de botón; encola la respuesta y devuelve el control para que `FSM_Monitor` asimile el cambio antes de la orden siguiente |
| `FSM_Display()` | Cada pasada | Cambio de página cuando `dirty`, y **un byte I2C** por pasada | No envía una página nueva si `DHT11_IsBusy()`; usa `Get_Tick()` para 100 ms de arranque, 2 ms entre páginas y 500 ms de refresco |
| `Outputs_Update()` | Cada pasada | D1 cada 500 ms, alarma cada 200 ms, un dígito del 7 segmentos, LOG cada 1 s, bombeo de TX | Lee el estado con getters; no modifica estado de las FSM |

**Temporización.** Las FSM usan `Get_Tick()` y resta sin signo (`now - tick >= periodo`), por lo que toleran el desbordamiento del contador de 1 ms. El DHT11 usa TIM6 a 1 MHz para medir pulsos de 27 µs y avanza un estado por pasada; `DHT11_IsBusy()` impide iniciar una transferencia de OLED mientras el sensor está midiendo. La UART utilizaba una ISR solo para encolar RX; `UART_TxPump()` saca un byte por pasada si `TXE` está activo. No hay `HAL_Delay`, `while (!flag)` ni interrupciones desactivadas en el lazo.

**Envio de OLED.** `OLED_Init()` sigue siendo bloqueante, pero ocurre una sola vez antes del superloop. Durante la operación, `OLED_UpdatePage()` es una FSM con estados `CMD_START → CMD_DATA → CMD_STOP → DATA_START → DATA_DATA → DATA_STOP`. Cada llamada escribe como máximo un byte en `TXDR` y consulta `TXIS` con `if`:

```c
case OLED_PUMP_DATA_DATA:
    if (LL_I2C_IsActiveFlag_TXIS(I2C1)) {
        LL_I2C_TransmitData8(I2C1, pump_data[pump_idx]);
        ++pump_idx;
        if (pump_idx == (OLED_WIDTH + 1U)) pump_state = OLED_PUMP_DATA_STOP;
    }
    break;
```

`FSM_Display` solo pasa a la página siguiente cuando la función devuelve `1` (`fsm_display.c:221`). Así el lazo sigue atendiendo botones, DHT11, UART y siete segmentos mientras el I2C transmite.

La inversión de la página ALARM (`A6`/`A7`) usa el mismo mecanismo: `OLED_SetInvert()` no transmite, solo deja el comando pendiente, y `OLED_Task()` lo bombea con la misma FSM. Por eso el parpadeo de la alarma tampoco detiene el lazo.

---

## 4. Prueba con eventos cercanos en el tiempo

**Prueba P1 — secuencia encadenada por UART (ejecutada en placa el 29 nov 2026).** Se enviaron `SET TH 20`, `MUTE`, `LOG ON`, `SET TH 30` en la misma sesión, con el lazo corriendo.

| Expectativa | Resultado observado |
|---|---|
| Bajar el umbral a 20 °C con T≈24 °C debe poner `ST=ALARM` | `SET TH 20` → `ST=ALARM` |
| `MUTE` solo es válido en ALARM; debe responder `OK MUTE=1` | `MUTE` → `OK MUTE=1`, buzzer/D4 apagados |
| `SET TH 30` debe devolver el sistema a MON | `SET TH 30` → `ST=MON` |
| `LOG ON` no debe detener el latido de D1 ni los comandos | Aparecieron líneas `LOG <tick> ...` cada 1 s y el sistema siguió respondiendo |

**Prueba P2 — ráfaga en un solo `write()` (`tools/test_eventos_cercanos.py`).** Envía `SET TH 20\nMUTE\nGET\n` como una sola escritura de 22 bytes y después `SET TH 80\nGET\n`. Muestra la marca de tiempo de cada respuesta. `FSM_Cmd` ejecuta una orden por pasada, así que `FSM_Monitor` alcanza a pasar a ALARM antes de procesar `MUTE`; sin esa serialización, `MUTE` respondería `ERR STATE` con el estado anterior.

```bash
~/.platformio/penv/bin/python tools/test_eventos_cercanos.py --port /dev/ttyACM0
```

| Expectativa | Resultado |
|---|---|
| Tres respuestas distintas, sin pérdida ni eco: `OK TH=20`, `OK MUTE=1` y `GET` con `TH=20 ST=ALARM` | **Observado en placa (3 dic 2026, firmware de 12272 B flash):** `OK TH=20`, `OK MUTE=1`, `OK T=21 H=64 L=38 TH=20 ST=ALARM SEN=3 OLED=1`. `MUTE` fue aceptado en la misma ráfaga, así que `FSM_Monitor` ya estaba en ALARM cuando se ejecutó |
| `SET TH 80` → `ERR RANGE` y `GET` sigue con `TH=20` | **Observado:** `ERR RANGE` y `GET` con `TH=20 ST=ALARM`; el umbral no cambió |

Resultado del script: `PASS`. Las tres respuestas de la ráfaga llegaron en un mismo bloque de lectura serial (marca 0,0504 s), por lo que la marca de tiempo no resuelve el orden entre ellas; el orden lo demuestra su contenido (`MUTE` solo es válido si ya estaba en ALARM). Tras la prueba se restauró `TH=30`.

Nota de hardware: el DHT11 sigue intermitente (jumper flojo). Durante la sesión varias tramas fallaron el checksum (`SEN=1`) y otras fueron válidas (`T=21 H=63`, `SEN=3`). P2 se ejecutó con `SEN=3`.

La prueba P1 demuestra que la FSM de comandos, la FSM de monitor y las salidas avanzan en el mismo periodo sin bloquearse entre sí. La P2 añade marcas de tiempo para sustentar el caso de eventos próximos.


### Alcance y límites de las pruebas automáticas

Los tres scripts de `tools/` (`test_uart.py`, `test_eventos_cercanos.py`, `test_100_comandos.py`) corren sobre la placa real con el firmware final; no son simulación. Son de **lazo abierto**: el script solo controla las entradas que llegan por UART (`SET TH`, `MUTE`, `LOG`) y no puede cambiar lo que miden los sensores. Es una prueba con hardware real, pero **parcial** respecto de un *hardware-in-the-loop* completo, porque el entorno estaba fijo (T ≈ 21 °C, H ≈ 65 %).

| Aspecto | Qué se hizo | Límite |
|---|---|---|
| Provocar la alarma | Se bajó el umbral con `SET TH 20` | La condición `T ≥ TH` es la misma, pero no se ejercita la ruta del DHT11 ante un cambio real de temperatura |
| Salida de la alarma | Se subió el umbral con `SET TH 30` | La histéresis se verificó por el umbral, no enfriando el sensor |
| LDR y potenciómetro | Fotos con distintos valores | No se automatizó el recorrido completo del rango |
| Botones, buzzer y OLED | Fotos y video | Verificación manual; no hay medición automática |
| Tiempos | Marcas de tiempo en P2 | No resuelven el orden de las respuestas dentro de una ráfaga |

Un *hardware-in-the-loop* completo exigiría simular el DHT11 y el LDR desde otra placa o un generador de señal, para controlar T, H y la luz desde el script; queda como mejora. A pesar de ese alcance, las pruebas detectaron un defecto real: el buffer TX de 128 B pierde respuestas en ráfagas largas (V04). El script se redactó con apoyo de IA y sus resultados se verificaron en la placa; el registro está en `docs/bitacora_ia.md`.

---

## 5. Requisitos ↔ pruebas y resultados

| Requisito | Prueba | Resultado |
|---|---|---|
| Sensores: DHT11, LDR y potenciómetro | `GET`, `DHT`, `POT`, tapa/linterna sobre el LDR | Trama real `61,0,24,5,90`: 61 % + 24 °C + checksum 90 válido. LDR invertido corregido: tapado `L≈0`, iluminado `L≈100` |
| Actuadores: OLED, 7 segmentos, LEDs, buzzer | Páginas OLED, conteo en 7 segmentos, D1–D3, `BUZ ON/OFF` | `OLED=1`, páginas TEMP/HUM y ALARM vistas; D1 a 1 Hz; D2 por luz baja; D3 en CONFIG; D4 y buzzer en ALARM (foto y video) |
| Protocolo UART | `GET`, `SET TH`, `LOG`, `MUTE`, `HELP`, `DHT`, `POT` | Respuestas `OK`/`ERR` verificadas por terminal y sin eco; prueba T08 (`tools/test_100_comandos.py`, 3 dic): 100 `GET` uno por uno → **100/100** respuestas válidas en 5,08 s; en ráfagas de 5 comandos → **60/100** (ver límite abajo) |
| Estructura: capas + FSM + superloop no bloqueante | Revisión de `main.c`, FSM y medición del lazo | Tres llamadas por pasada, sin esperas activas en las FSM; el I2C de página pasó de espera por byte a bombeo por pasada |
| Coordinación concurrente | P1 y P2 | P1 y P2 observadas en placa; P2 `PASS` el 3 dic 2026 |
| Caso de operación normal | `GET` con sensores estables | `OK T=24 H=61 L=80 TH=30 ST=MON SEN=3 OLED=1` (sesión de placa del 29 nov/1 dic) |
| Condición límite | `MUTE` fuera de ALARM; rango del umbral; sensor desconectado | `MUTE` fuera de ALARM → `ERR STATE` (observado). `SET TH 80` → `ERR RANGE` y umbral intacto (observado en P2, 3 dic). Desconexión del DHT11 con el sistema en ALARM: `SEN` cayó de 3 a 1 y se mantuvo en 1 mientras estuvo desconectado; la alarma **no** se canceló (ver abajo). Reconectado, `SEN=3` y `SET TH 30` devolvió `ST=MON` |

**Caso límite adicional: pérdida del DHT11 (prueba del 3 dic 2026, sistema en ALARM con `TH=20`, `T=21`).** Se hizo `GET` cada segundo durante 50 s mientras se desconectaba y reconectaba el cable DATA:

```text
[ 10.3 s] ... TH=20 ST=ALARM SEN=3
[ 12.3 s] ... TH=20 ST=ALARM SEN=1     <- bit DHT11 cae (>3 s sin trama válida)
[ 14.3 s] ... TH=20 ST=ALARM SEN=3     <- llega una trama válida
[ 33.3 s] ... TH=20 ST=ALARM SEN=1
[ 49.3 s] ... TH=20 ST=ALARM SEN=1     <- sigue sin sensor, ST=ALARM, T=21 congelada
(reconectado) SET TH 30 -> OK TH=30 ; GET -> ST=MON SEN=3
```

Resultados y límites de la prueba:
- `app.c` limpia el bit1 de `sensor_ok` tras `DHT_STALE_MS` = 3 s sin trama válida: se observó `SEN` pasar de 3 a 1 y quedarse en 1 sin sensor.
- **La alarma se mantiene sin sensor.** En `MON_ALARM`, `FSM_Monitor` solo sale cuando hay DHT11 válido y `T <= TH-1` (`fsm_monitor.c:83-85`). Con el sensor perdido, `ST=ALARM` permanece y `T` queda con el último valor. Es un comportamiento *fail-safe* deliberado: no se apaga una alarma sin una lectura que confirme que bajó la temperatura. Lo contrario no ocurre: sin DHT11 válido el sistema **no entra** en ALARM desde MONITOR.
- El jumper flojo hizo que `SEN` alternara entre 3 y 1 también con el cable puesto (12–30 s), por lo que la marca exacta del instante de desconexión no es nítida en este registro. El estado final (`SEN=1` sostenido de 33 a 49 s) y la recuperación al reconectar sí son claros.
- Luz y comandos UART siguieron respondiendo durante toda la pérdida del sensor (`L` varió, `GET` contestó cada segundo).

### Evidencia visual: páginas de la OLED con S1

Fotos tomadas en placa el 3 dic 2026. En estado MONITOR, S1 recorre tres páginas; el 7 segmentos sigue mostrando `TTHH` (temperatura y humedad) en las tres.

| Página | Qué muestra | Foto |
|---|---|---|
| Ambiente (`DSP_ENV`) | `TEMP 21 C`, `HUM 65 %`; 7 segmentos `2165` | ![Página de ambiente](img/oled_pagina_env.jpeg) |
| Luz (`DSP_LIGHT`) | `LUZ 28 %` con barra proporcional; 7 segmentos `2167` | ![Página de luz](img/oled_pagina_luz.jpeg) |
| Estado (`DSP_STATUS`) | `MONITOR`, `TH=30 SEN=3`, `L=33 LOG=0`; 7 segmentos `2166` | ![Página de estado](img/oled_pagina_estado.jpeg) |

Lo que se observa y lo que demuestra:
- **Salida observable desde el sensor:** `21` y `65` en la OLED coinciden con las dos primeras cifras de cada mitad del 7 segmentos (`21|65`), y con `GET` (`T=21 H=64/65`). Un mismo dato del DHT11 llega a dos salidas distintas.
- **Sin parpadeo en el 7 segmentos:** los cuatro dígitos aparecen encendidos en las tres fotos mientras la OLED se refresca por I2C. Es la consecuencia visible de enviar un byte por pasada en lugar de bloquear el lazo.
- **Defecto detectado en la foto de estado:** el signo `=` se dibujaba como dos barras verticales (`THII30`). Era el glifo `=` de `ssd1306.c`, definido como `{0x00,0x7F,0x00,0x7F,0x00}`; se corrigió a `{0x14,0x14,0x14,0x14,0x14}` y se recargó la placa. Una carga intermedia usó un `firmware.bin` desactualizado y el `=` grande siguió mal en CONFIG; tras regenerar el binario y recargar, las fotos de estado y CONFIG muestran `=` correcto (`TH=30 SEN=3`, `TH=36`, `TH=50`).
- **Estado del sensor:** en la foto corregida `SEN=3` (ADC + DHT11 válido). En la primera toma de esta página había salido `SEN=1` (DHT11 sin trama válida reciente), consistente con la intermitencia del jumper descrita en la sección 4.

### Evidencia visual: página CONFIG (edición del umbral)

Con S3 se entra en `MON_CONFIG` y el potenciómetro (PC0) fija el umbral, que va de 20 a 50 °C. La OLED y el 7 segmentos siguen el valor en vivo; S3 guarda.

| Umbral editado | OLED | 7 segmentos | Foto |
|---|---|---|---|
| 36 | `CONFIG`, `TH=36`, `S3 GUARDAR` | `tH36` | ![CONFIG 36](img/oled_config_th36.jpeg) |
| 50 (límite superior) | `CONFIG`, `TH=50`, `S3 GUARDAR` | `tH50` | ![CONFIG 50](img/oled_config_th50.jpeg) |

La segunda foto es también una **condición límite**: 50 °C es el máximo permitido, igual que `SET TH 80` → `ERR RANGE` por UART. En ambas fotos la OLED y el 7 segmentos muestran el mismo valor, cada uno desde su propia ruta de salida, mientras la mano mueve el potenciómetro y el lazo sigue sin bloquearse.


### Evidencia visual: ALARMA

Se bajó el umbral a 20 °C con `SET TH 20` mientras la temperatura medida era 21 °C, con lo que `FSM_Monitor` pasó a `MON_ALARM`.

| Estado | OLED | Salidas | Foto |
|---|---|---|---|
| ALARM (`T=21` ≥ `TH=20`) | `ALARMA!`, `T=21 TH=20` | D4 encendido, 7 segmentos `2167` | ![Alarma](img/alarma_th20.jpeg) |

Una foto fija no muestra el parpadeo. En ALARM, D4 y el buzzer conmutan cada 200 ms y la OLED invierte su imagen periódicamente mediante `OLED_SetInvert()` (comando diferido, `OLED_Task()`). Esa conmutación está en el video: [Video de la alarma en Drive](https://drive.google.com/file/d/1AisXMPGbYVCuvxHgs4JDaL93_okTg5un/view?usp=drivesdk). El 7 segmentos sigue refrescándose sin parpadeo mientras ocurre.

---

## 6. De la entrada a la salida observable

**Ejemplo 1 — comando por UART.** Secuencia real para `SET TH 20\n`:

1. La ISR de USART2 (`uart.c`) lee `RDR` y encola los bytes en `rx_buffer`; no hace eco ni espera.
2. `Inputs_Update()` no toca UART; `PSM_Process()` llama a `FSM_Cmd()` (`app.c:229`).
3. `FSM_Cmd()` lee hasta 16 bytes por pasada (`fsm_cmd.c:189`), pasa por `CMD_COLLECT`, y con `\n` ejecuta `Cmd_Execute()`.
4. `Cmd_Execute()` valida el rango y llama a `Monitor_SetThreshold(20)` (`fsm_cmd.c:148`), dueña del umbral.
5. `FSM_Monitor()` evalúa `T >= TH` en la misma vuelta siguiente del lazo; con T=24 °C pasa a `MON_ALARM`.
6. `Outputs_Update()` enciende D4 y buzzer con patrón de 200 ms (`app.c:266-277`), actualiza el valor del 7 segmentos con `FSM_Write_D4(msg)` (`app.c:287`) y `FSM_Display()` dibuja la página ALARM en la OLED; `UART_TxPump()` devuelve `OK TH=20\r\n`.

**Ejemplo 2 — pulsación de S1.** `Sx_Scan()` lee el pin en `Inputs_Update()`, el antirrebote de 30 ms valida el flanco y publica el evento. `FSM_Monitor()` y `FSM_Display()` ven el mismo evento con `App_PeekButtons()`; `FSM_Display()` cambia de `DSP_ENV` a `DSP_LIGHT` solo en `MON_MONITOR` y llama a `App_ConsumeS1()` (`fsm_display.c:176-187`). La salida observable es la nueva página OLED en menos de un ciclo de refresco.

### Decisión técnica justificada

**Subir el reloj a 80 MHz y mantener todo por sondeo.** A 4 MHz el lazo tardaba unos 80 µs y el DHT11 daba pulsos altos de `hi=164 µs` medidos por `DHT`; el muestreo perdía flancos y `idx` no avanzaba. Con PLL a 80 MHz desde HSI16 y TIM6 a 1 MHz, la FSM del DHT11 muestrea a 35 µs del flanco de subida y valida checksum. Evidencia: trama `61,0,24,5,90` y `GET` con `SEN=3`.

**Bombeo de I2C por byte en lugar de transferencia bloqueante.** Con 128 bytes de datos y 100 kHz, un byte cuesta 9 bits / 100 kHz = 90 µs. Una página completa ocupa ≈ 11,7 ms en el bus, y ocho páginas ≈ 97 ms. Antes del cambio, `I2C_WaitTx()` mantenía el lazo detenido durante ese tiempo: el dígito activo del siete segmentos quedaba fijo y los otros tres apagados, produciendo el parpadeo visible incluso con número constante. Después del cambio, `OLED_UpdatePage()` escribe un byte por pasada y devuelve `0` hasta terminar; el multiplexado del siete segmentos y la FSM del DHT11 siguen avanzando. Costo del cambio: el framebuffer se copia a `pump_data[]` al iniciar cada página (129 B), y la FSM conserva su estado en variables `static`.

---

## 7. Evidencias y pendientes

**Evidencia en el repositorio:** fotos en `docs/img/` (páginas de la OLED, CONFIG con `TH=36` y `TH=50`, ALARMA); video de la alarma (enlace en la sección 5); trazas UART del 29 nov, 1 dic y 3 dic (P1, P2 y pérdida del DHT11); registro de decisiones en `docs/bitacora_ia.md`; diagramas y matrices en `docs/Propuesta_Proyecto_Final.pdf`; scripts `tools/test_uart.py` y `tools/test_eventos_cercanos.py`.

**Limitaciones conocidas, dichas con franqueza:**
- El DHT11 es intermitente por un jumper flojo: durante las pruebas `SEN` alterna entre 3 y 1. Con `SEN=1` no se evalúa la alarma desde MONITOR.
- Sin DHT11 válido, una alarma ya activa se mantiene (comportamiento fail-safe descrito en la sección 5).
- Las marcas de tiempo de P2 no resuelven el orden de las respuestas de una misma ráfaga; el orden lo demuestra su contenido.
- **Límite del buffer TX de la UART (prueba T08, 3 dic 2026).** Con un comando a la vez, 100 `GET` dieron 100/100 respuestas. Enviando 5 `GET` en un solo `write()`, solo llegaron 3 de 5 por grupo (60/100). Causa: `FSM_Cmd` encola las respuestas en microsegundos, cada `GET` ocupa 45 B y el buffer TX es de 128 B (`UART_TX_SIZE`); `UART_TxWrite` es todo-o-nada y descarta lo que no cabe. El protocolo funciona para uso interactivo y para ráfagas cuyas respuestas sumen menos de 128 B (P2: 66 B). Una ráfaga con respuestas largas pierde las últimas. Mejora posible: subir `UART_TX_SIZE` a 256 B (+128 B de RAM) o que `FSM_Cmd` no ejecute una orden si no cabe su respuesta.
- El buzzer y el parpadeo de D4 y de la OLED en ALARM se documentan en el video, no en fotos fijas.

---

## 8. Métricas del firmware

Medidas sobre el código fuente del proyecto (sin `.pio/`, sin CMSIS y sin `STM32L4xx_LL_Drivers`), el 3 dic 2026.

**Tamaño del código**

| Capa | Archivos `.c` | Archivos `.h` | Líneas totales | Líneas de código | Funciones |
|---|---:|---:|---:|---:|---:|
| `Core/` | 1 | 1 | 82 | 53 | 2 |
| `Application/` | 4 | 5 | 992 | 813 | 27 |
| `Drivers/DRV/` (drivers nuevos) | 6 | 6 | 1193 | 928 | 49 |
| **Código propio** | **11** | **12** | **2267** | **1794** | **78** |
| `Drivers/LIB/` (del profesor, sin modificar) | 3 | 3 | 553 | 364 | 28 |
| **Total con LIB** | **14** | **15** | **2820** | **2158** | **106** |

*Líneas de código* = líneas que no están vacías ni son solo comentario. *Funciones* = definiciones en los `.c`, contadas con un script (valor aproximado). Más herramientas de apoyo: 3 scripts Python en `tools/` (188 líneas) y 5 documentos en `docs/` y raíz.

**Estructura del sistema**

| Métrica | Valor |
|---|---|
| Drivers | **9**: 6 nuevos (`adc`, `dht11`, `shield_out`, `ssd1306`, `tim_us`, `uart`) y 3 del profesor (`mf_shield`, `systick`, `keypad`) |
| Máquinas de estados | **5**: `FSM_Monitor` (4 estados), `FSM_Cmd` (4), `FSM_Display` (5 páginas y 4 estados de arranque), FSM del DHT11 (9 estados) y FSM de envío I2C de la OLED (10 estados) |
| Periféricos del microcontrolador | **8**: SysTick, GPIO, ADC1, USART2, I2C1, TIM6, NVIC y PLL/Flash |
| Comandos UART | **11**: `GET`, `HELP`, `DHT`, `POT`, `BUZ ON`, `BUZ OFF`, `BUZ DBG`, `SET TH`, `LOG ON`, `LOG OFF`, `MUTE` (los tres `BUZ` y `DHT` son de depuración) |
| Páginas de la OLED | 5: ambiente, luz, estado, configuración y alarma |
| Llamadas en el superloop | 3: `Inputs_Update()`, `PSM_Process()`, `Outputs_Update()` |
| Sensores / actuadores | 3 / 5: DHT11, LDR y potenciómetro; OLED, 7 segmentos, LEDs D1–D4, buzzer y UART |
| Requisitos verificados | 18 (matriz de la sección 9) |

**Memoria (compilación `release`, `pio run -e nucleo_l476rg`)**

| Recurso | Uso | Capacidad | Porcentaje |
|---|---:|---:|---:|
| RAM de variables (`.data` 112 B + `.bss` 1652 B) | 1764 B | 96 KB | 1,8 % |
| Flash, medida por PlatformIO | 12280 B | 1 MB | 1,2 % |
| Flash, incluida tabla de vectores e inicializadores | 12680 B | 1 MB | 1,2 % |

Además, el script del enlazador reserva 1540 B para pila y heap (`_Min_Stack_Size` 0x400 y `_Min_Heap_Size` 0x200), que no están en la cifra de 1764 B.

**Tiempos de diseño** (calculados, no medidos con osciloscopio)

| Tarea | Periodo / duración |
|---|---|
| Lectura del ADC | cada 100 ms, con cuatro muestras promediadas |
| Lectura del DHT11 | un intento cada 2,5 s (`COOLDOWN_MS`; el sensor exige al menos 1 s); la FSM de 9 estados avanza un paso por pasada. Se invalida el dato si pasan 3 s sin trama válida |
| Refresco de la OLED | cada 500 ms, página por página |
| Una página de la OLED en el bus I2C | ≈ 11,7 ms a 100 kHz; el cuadro de 8 páginas, ≈ 97 ms |
| Antirrebote de botones | 30 ms |
| Latido D1 / parpadeo de alarma | 500 ms / 200 ms |
| Registro `LOG` | cada 1 s |

---

## 9. Matriz de verificación final

Estado: ✅ **Cumple** · 🟡 **Parcial** (funciona con una limitación o no se pudo comprobar del todo) · ❌ **No cumple** (no funciona como se pretendía). Las pruebas se ejecutaron en placa el 3 dic 2026 salvo que se indique otra fecha.

| ID | Requisito | Prueba / evidencia | Estado | Observación |
|---|---|---|---|---|
| V01 | Superloop no bloqueante, capas Core/Application/Drivers, sin RTOS | Revisión de `main.c` y de las FSM; OLED por un byte por pasada (sección 3); `Drivers/LIB/` intacto | ✅ | Hay esperas acotadas solo fuera del lazo normal: arranque (`OLED_Init`, reloj/PLL, calibración del ADC) y la lectura del ADC, que sondea EOC con tope de intentos |
| V02 | Comandos UART con respuesta `OK`/`ERR` | `GET`, `SET TH`, `LOG`, `MUTE`, `HELP`, `DHT`, `POT` (29 nov, 1 y 3 dic) | ✅ | Sin eco; respuesta terminada en `\r\n` |
| V03 | 100 comandos seguidos, uno a uno | `tools/test_100_comandos.py`, variante A | ✅ | 100/100 respuestas válidas en 5,08 s |
| V04 | Varios comandos en una ráfaga, con respuestas largas | `tools/test_100_comandos.py`, variante B (5 `GET` por `write()`) | ❌ | Solo 60/100 respuestas. El buffer TX es de 128 B y cada `GET` responde 45 B; `UART_TxWrite` descarta lo que no cabe. Los comandos sí se ejecutan, se pierde la respuesta. Se deja documentado y sin corregir |
| V05 | Eventos cercanos en el tiempo | P1 (29 nov) y P2 (`tools/test_eventos_cercanos.py`): `SET TH 20`, `MUTE`, `GET` en un `write()` + `SET TH 80` | ✅ | P2 `PASS`; las respuestas de la ráfaga suman unos 66 B, dentro del buffer. Las marcas de tiempo no distinguen el orden; lo prueba el contenido |
| V06 | Sensor DHT11 (temperatura y humedad) | `GET`, `DHT`; trama `61,0,24,5,90`; `T=21 H=65` el 3 dic | 🟡 | Lecturas válidas, pero intermitentes por un jumper flojo: fallan checksums y `SEN` alterna entre 3 y 1 |
| V07 | LDR por ADC y aviso de luz baja (D2) | `L` varía con la luz; página `LUZ 28 %` (foto); D2 observado el 1 dic | ✅ | La comprobación de D2 no se repitió el 3 dic |
| V08 | Potenciómetro fija el umbral en CONFIG | Fotos `TH=36` y `TH=50` con `tH36`/`tH50` en el 7 segmentos | ✅ | El valor coincide en OLED y 7 segmentos |
| V09 | Condición límite del umbral | `SET TH 80` → `ERR RANGE`, umbral intacto; `TH=50` en CONFIG | ✅ | Rango válido 20–50 °C |
| V10 | OLED SSD1306 por I2C, tres páginas con S1 | Fotos de ambiente, luz y estado | ✅ | Se corrigió el glifo `=` y `MON` → `MONITOR` |
| V11 | 7 segmentos sin parpadeo | Fotos con los cuatro dígitos encendidos mientras la OLED se refresca | ✅ | Consecuencia del I2C no bloqueante |
| V12 | Alarma por umbral: estado, OLED y D4 | Foto `ALARMA! T=21 TH=20` con D4 encendido; video | ✅ | Entra solo con DHT11 válido (`SEN=3`) |
| V13 | Parpadeo de D4 y de la OLED, y buzzer en ALARM | Video (enlace en la sección 5); observación del autor en placa | ✅ | El parpadeo no se aprecia en foto fija y se documenta en el video. El buzzer sonó en ALARM y se silenció con S2 (observado por el autor; no hay medición de audio) |
| V14 | `MUTE` | Por UART: `OK MUTE=1` en ALARM, `ERR STATE` fuera de ALARM; botón físico S2 en placa | ✅ | S2 apaga D4 y el buzzer. La OLED sigue mostrando `ALARMA!` porque `MUTE` solo silencia: el estado sigue siendo ALARM hasta que `T <= TH-1` |
| V15 | Botones S1 y S3 | S1 cambia las tres páginas; S3 entra en CONFIG (fotos) | ✅ | Antirrebote de 30 ms |
| V16 | Pérdida del DHT11 durante la operación | Registro de 50 s con desconexión (sección 5) | 🟡 | `SEN` pasa de 3 a 1. **Una alarma ya activa no se cancela sin sensor** (fail-safe): `ST=ALARM` y `T` congelada hasta que haya lectura válida. Sin sensor el sistema no entra en ALARM |
| V17 | Registro `LOG` periódico | P1 (29 nov): líneas `LOG` cada 1 s sin detener el sistema | ✅ | No se repitió el 3 dic |
| V18 | Documentación y uso de IA | Informe, README, propuesta PDF, bitácora de IA | ✅ | La responsabilidad técnica es del autor |

### Dónde no funciona o funciona con límites

1. **Ráfagas de comandos con respuestas largas pierden respuestas (V04, ❌).** Sin corregir; se describe en la sección 7. Uso normal, un comando a la vez, no se ve afectado.
2. **DHT11 intermitente (V06, 🟡).** Es un problema físico del jumper; el firmware valida checksum y descarta las tramas malas.
3. **Sin sensor, la alarma activa persiste (V16, 🟡).** Es una decisión de diseño, no una falla: no se apaga una alarma sin una lectura que confirme que bajó la temperatura.
4. **`MUTE` no cancela la alarma.** Silencia buzzer y D4, pero la pantalla y el estado siguen en ALARM hasta que baje la temperatura. Es el comportamiento previsto, no una falla.
5. **Sin medición de audio del buzzer.** Que sonó y se silenció es una observación del autor, apoyada en el video.
