# 🌡️ AmbiGuard — Estación de monitoreo ambiental con alarma

<img src="docs/img/logo_dennir.png" align="right" width="170" alt="DENNIR">

![PlatformIO](https://img.shields.io/badge/PlatformIO-CMSIS%20%2B%20LL-orange?style=flat-square)
![MCU](https://img.shields.io/badge/MCU-STM32L476RG-blue?style=flat-square)
![Reloj](https://img.shields.io/badge/reloj-80%20MHz-informational?style=flat-square)
![Memoria](https://img.shields.io/badge/RAM%201764%20B%20%7C%20flash%2012280%20B-green?style=flat-square)
![Sin RTOS](https://img.shields.io/badge/superloop-sin%20RTOS-purple?style=flat-square)
![Verificación](https://img.shields.io/badge/verificaci%C3%B3n-15%E2%9C%85%20%7C%202%F0%9F%9F%A1%20%7C%201%E2%9D%8C-yellow?style=flat-square)
![Licencia](https://img.shields.io/badge/licencia-MIT-lightgrey?style=flat-square)

## ¿Qué es?

**AmbiGuard** es un dispositivo de monitoreo ambiental con alarma. Mide **temperatura, humedad y luz**, muestra los datos en una **pantalla OLED** y en un **display de 7 segmentos**, y dispara una **alarma visual y sonora** cuando la temperatura supera un umbral que se ajusta con un potenciómetro o por comando. Un PC lo supervisa y configura por **UART** con comandos ASCII.

Está construido sobre una **NUCLEO-L476RG + Multifunction Shield**, en **C con CMSIS y drivers LL** (sin HAL y sin RTOS). Todo el firmware avanza en un **superloop no bloqueante** con máquinas de estados: ningún estado espera dentro del lazo, ni siquiera el sensor DHT11 ni el envío por I2C a la OLED.

| Ambiente | Luz | Estado |
|:---:|:---:|:---:|
| <img src="docs/img/oled_pagina_env.jpeg" width="230"> | <img src="docs/img/oled_pagina_luz.jpeg" width="230"> | <img src="docs/img/oled_pagina_estado.jpeg" width="230"> |

| Edición del umbral | Límite superior | Alarma |
|:---:|:---:|:---:|
| <img src="docs/img/oled_config_th36.jpeg" width="230"> | <img src="docs/img/oled_config_th50.jpeg" width="230"> | <img src="docs/img/alarma_th20.jpeg" width="230"> |

## ✨ Características

| Función | Cómo se hace | Estado |
|---|---|:---:|
| Temperatura y humedad | DHT11 en PB10, FSM de 9 estados con TIM6 a 1 MHz | ✅ |
| Luz ambiente | LDR en ADC1, 4 muestras promediadas cada 100 ms | ✅ |
| Umbral de alarma | Potenciómetro en modo CONFIG (20–50 °C) o `SET TH n` | ✅ |
| Alarma | D4 y buzzer a 200 ms, `MUTE`, histéresis de 1 °C | ✅ |
| Visualización | OLED SSD1306 128×64 por I2C + 7 segmentos (74HC595) | ✅ |
| Protocolo | USART2 115200 8N1, 11 comandos, buffer circular en RX | ✅ |
| Registro periódico | `LOG ON` envía una línea por segundo | ✅ |
| Concurrencia | Superloop con 3 FSM + 2 FSM de driver, sin RTOS | ✅ |
| Pérdida del sensor | `SEN` baja a 1; una alarma activa se mantiene (fail-safe) | 🟡 |
| Ráfagas largas por UART | El buffer TX de 128 B descarta respuestas que no caben | ❌ |

## 🧠 Arquitectura

```text
 Sensores                   NUCLEO-L476RG (80 MHz)                  Salidas
 DHT11 (PB10) ─┐       ┌─────────────────────────────┐       ┌─ OLED SSD1306 (I2C1)
 LDR   (PC1)  ─┼──────▶│ Inputs_Update()             │──────▶├─ 7 segmentos (74HC595)
 Pot   (PC0)  ─┤       │   botones · ADC · DHT11     │       ├─ LEDs D1–D4
 S1 S2 S3     ─┘       ├─────────────────────────────┤       └─ Buzzer (PB3)
                       │ PSM_Process()               │
 PC ◀── UART ─────────▶│   FSM_Monitor · FSM_Cmd     │
 (PA2 TX / PA3 RX)     │   FSM_Display               │
                       ├─────────────────────────────┤
                       │ Outputs_Update()            │
                       │   LEDs · alarma · TX · LOG  │
                       └─────────────────────────────┘
                              superloop (main.c)
```

```c
for (;;) {
    Inputs_Update();   // leer
    PSM_Process();     // decidir
    Outputs_Update();  // actuar
}
```

**Capas:** `Core/` (reloj y lazo) → `Application/` (FSM y estado) → `Drivers/DRV/` (drivers nuevos) · `Drivers/LIB/` (del curso, sin modificar) → LL/CMSIS → hardware. Cada capa solo llama a la inferior.

## 📁 Estructura

```text
AmbiGuard/
├── platformio.ini
├── Core/
│   ├── Include/main.h
│   └── Source/main.c              reloj a 80 MHz, SysTick y superloop
├── Application/
│   ├── Include/                   app.h, app_types.h, fsm_*.h
│   └── Source/
│       ├── app.c                  estado publicado, E/S, LOG
│       ├── fsm_monitor.c          IDLE / MONITOR / ALARM / CONFIG
│       ├── fsm_cmd.c              analizador de comandos UART
│       └── fsm_display.c          páginas de la OLED
├── Drivers/
│   ├── DRV/                       adc, uart, dht11, tim_us, ssd1306, shield_out
│   ├── LIB/                       mf_shield, systick, keypad (material del curso)
│   ├── STM32L4xx_LL_Drivers/
│   └── CMSIS/
├── tools/                         scripts de prueba por UART
└── docs/                          informe, propuesta (PDF y fuente), evidencias
```

## 🔌 Hardware

| Elemento | Interfaz | Pin |
|---|---|---|
| NUCLEO-L476RG | PLL a 80 MHz desde HSI16 | — |
| DHT11 | 1 hilo (digital) | PB10 |
| LDR | ADC1_IN2 | PC1 |
| Potenciómetro externo | ADC1_IN1 | PC0 |
| Botones S1 / S2 / S3 | GPIO | PA1 / PA4 / PB0 |
| LEDs D1 / D2 / D3 / D4 | GPIO | PA5 / PA6 / PA7 / PB6 |
| Buzzer | GPIO, activo en bajo | PB3 |
| 74HC595 (7 segmentos) | bit-banging | PB5 LCLK · PA8 SRCLK · PA9 SER |
| OLED SSD1306 | I2C1 a 100 kHz | PB8 SCL · PB9 SDA |
| PC | USART2 115200 8N1 (ST-Link) | PA2 TX · PA3 RX |

## ⌨️ Comandos UART

Cada comando termina en `\n`. El firmware no hace eco de lo que escribes.

| Comando | Respuesta | Qué hace |
|---|---|---|
| `GET` | `OK T=21 H=65 L=33 TH=30 ST=MON SEN=3 OLED=1` | Estado completo |
| `SET TH 25` | `OK TH=25` · `ERR RANGE` · `ERR ARG` | Cambia el umbral (20–50 °C) |
| `MUTE` | `OK MUTE=1` · `ERR STATE` | Silencia D4 y buzzer; solo en ALARM |
| `LOG ON` / `LOG OFF` | `OK LOG=1` / `OK LOG=0` | Registro de una línea por segundo |
| `HELP` | `OK HELP ...` | Lista los comandos |
| `DHT` · `POT` | `OK DHT ...` · `OK POT=n` | Diagnóstico del sensor y del ADC |
| `BUZ ON` / `BUZ OFF` / `BUZ DBG` | `OK BUZ=...` | Depuración del buzzer |

`SEN` es un campo de bits: bit 0 = ADC activo, bit 1 = DHT11 con trama válida (`SEN=3`: ambos).

## 🔁 Estados

| Estado | Qué hace | Sale a |
|---|---|---|
| `MON_IDLE` | Espera la primera lectura válida del DHT11 (máx. 5 s) | MONITOR |
| `MON_MONITOR` | Compara `T` con `TH`; S1 recorre ambiente, luz y estado | ALARM si `T ≥ TH`; CONFIG con S3 |
| `MON_ALARM` | D4 y buzzer a 200 ms; S2 los silencia | MONITOR si `T ≤ TH − 1` (histéresis) |
| `MON_CONFIG` | El potenciómetro fija `TH`; S3 guarda | MONITOR (S3 o 10 s sin cambios) |

## 🛠️ Decisiones técnicas

- **I2C no bloqueante.** Un envío bloqueante de la OLED congelaba el lazo unos 97 ms por cuadro y hacía parpadear el 7 segmentos. `OLED_UpdatePage()` es una FSM de 10 estados que escribe **un byte por pasada**.
- **DHT11 por FSM.** Con TIM6 a 1 MHz y sin espera activa, cada llamada avanza un estado. Un checksum válido y un rango de valores deciden si la trama se publica.
- **Una orden UART por pasada.** `FSM_Monitor` asimila el cambio antes de la siguiente orden, así una ráfaga como `SET TH 20`, `MUTE`, `GET` se resuelve en orden.
- **ISR mínima.** La interrupción de USART2 solo encola el byte; todo lo demás ocurre en el lazo.

## 📊 Métricas

| | Valor |
|---|---|
| Código propio (Core + Application + DRV) | 11 `.c` · 12 `.h` · 2267 líneas · 78 funciones |
| Con los drivers del curso | 14 `.c` · 15 `.h` · 2820 líneas · 106 funciones |
| Drivers | 9 (6 nuevos y 3 del curso) |
| Máquinas de estados | 5 |
| RAM / flash | 1764 B (1,8 %) / 12280 B (1,2 %) |

## ✅ Verificación

La matriz completa está en el [informe](docs/INFORME_FINAL.md#9-matriz-de-verificación-final): **15 requisitos cumplen, 2 cumplen con límites y 1 no cumple**.

**Límites conocidos:**
- ❌ **Ráfagas con respuestas largas:** el buffer TX de 128 B descarta las respuestas que no caben. Con un comando a la vez, 100/100; en ráfagas de 5 `GET`, 60/100.
- 🟡 **DHT11 intermitente** si el jumper de datos está flojo: `SEN` alterna entre 3 y 1.
- 🟡 **Sin sensor, una alarma activa se mantiene** hasta que haya una lectura válida (fail-safe).
- 🟡 **Pruebas automáticas de lazo abierto:** corren sobre la placa real, pero el entorno está fijo y la alarma se provoca bajando el umbral.

## 🚀 Compilar y probar

Requiere [PlatformIO](https://platformio.org/) y una NUCLEO-L476RG conectada.

```bash
pio run -e nucleo_l476rg                 # compilar
pio run -e nucleo_l476rg -t upload       # cargar por ST-Link
pio device monitor                       # monitor serial a 115200
```

Pruebas por UART (necesitan `pip install pyserial` y el puerto libre, sin el monitor abierto):

```bash
python tools/test_uart.py --port /dev/ttyACM0 --cmd GET --cmd "SET TH 20"
python tools/test_eventos_cercanos.py --port /dev/ttyACM0   # ráfaga de comandos
python tools/test_100_comandos.py --port /dev/ttyACM0       # pérdida de respuestas
```

Sesión de ejemplo:

```text
> GET
OK T=21 H=65 L=33 TH=30 ST=MON SEN=3 OLED=1
> SET TH 20
OK TH=20
> GET
OK T=21 H=65 L=33 TH=20 ST=ALARM SEN=3 OLED=1
> MUTE
OK MUTE=1
> SET TH 30
OK TH=30
```

## 🗺️ Fases

| Fase | Estado |
|---|:---:|
| Arquitectura, FSM y protocolo | ✅ |
| UART, ADC, 7 segmentos, LEDs y buzzer | ✅ |
| OLED SSD1306 por I2C, envío no bloqueante | ✅ |
| DHT11 por FSM con TIM6 | ✅ |
| Integración, pruebas y evidencias | ✅ |
| Hardware-in-the-loop completo (simular DHT11 y LDR) | ⬜ |
| Aviso en pantalla cuando no hay sensor (hoy muestra 0) | ⬜ |
| Buffer TX mayor o control de flujo | ⬜ |

## 📚 Documentación

- [`docs/INFORME_FINAL.md`](docs/INFORME_FINAL.md): propósito, arquitectura, concurrencia, pruebas, métricas y matriz de verificación.
- [`docs/Propuesta_Proyecto_Final.pdf`](docs/Propuesta_Proyecto_Final.pdf): diseño completo con diagramas (fuente `.tex` incluida).

## 🧰 Stack

C · CMSIS + STM32L4 LL · PlatformIO · ST-Link · Python con `pyserial` para las pruebas · LaTeX y TikZ para el documento.

## Autor

**Yeison Dénnir Termal Cuastumal**, Ingeniería Electrónica — Universidad Nacional de Colombia 2026.

## Licencia

[MIT](LICENSE). Los drivers de `Drivers/LIB/` son material del curso de Estructuras Computacionales y se usan sin modificar.
