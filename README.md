# STM32F407 + LAN8720A — Dashboard en tiempo real con FreeRTOS + LwIP

Servidor web en tiempo real para la placa **MCUDev Black F407VE** (STM32F407VET6)
con un módulo Ethernet **LAN8720A** por RMII, ahora sobre **STM32 HAL + FreeRTOS
(V10.3.1) + LwIP (netconn)**, sin STM32duino.

Es la evolución "RTOS" del proyecto hermano
[stm32f407-lan8720a](https://github.com/lalax-systems/stm32f407-lan8720a):
mismo hardware y mismo dashboard, pero con el firmware organizado en tareas
FreeRTOS y mostrando en la propia web el estado del planificador (tareas,
prioridades, stack libre y % de CPU).

![Dashboard FreeRTOS servido por la placa](docs/images/dashboard.png)

## Qué incluye

- **FreeRTOS** (kernel 10.3.1, port Cortex-M4F, `heap_4`) con tareas:
  `EthIf` (input Ethernet), `TCP/IP` (LwIP), `EthLink` (enlace PHY), `http`,
  `telemetry`, `led` e `IDLE`.
- **LwIP** con API **netconn** (sin sockets POSIX) y `sys_arch` para FreeRTOS.
- **Dashboard web** autocontenido (HTML/CSS/JS embebidos en flash) que se
  actualiza cada segundo: red, temperatura interna, VDDA, uptime, peticiones,
  latencia, UID/flash/Device ID, control PWM del LED D2 y **tabla de tareas
  FreeRTOS**.
- **API JSON**:
  - `GET /api/status` — estado general (mismos campos que la versión Arduino).
  - `GET /api/tasks` — lista de tareas con estado, prioridad, stack libre (bytes)
    y % de CPU (delta calculado con el contador de ciclos DWT).
  - `GET /api/led?b=0..100` — brillo PWM del LED D2 (también `on=1`/`on=0`).
- **HAL ETH (API nueva)** con PHY **LAN8720A en dirección 1**, auto-negociación
  y configuración de velocidad/dúplex, y los pines RMII de la Black F407VE.
- **Telemetría interna** por registros ADC (`ATEMP`, `AVREF`, `VREFINT`,
  `TS_CAL1/2`) y **PWM del LED D2** por TIM3, ambos sin librerías Arduino.
- **Makefile** con `arm-none-eabi-gcc` (autodetecta el toolchain xpack que
  instala el core STM32duino), empaquetado del dashboard con Python y targets
  de grabación por **DFU** y **pyOCD**.

Probado con: STM32F407VET6 (Black F407VE), módulo LAN8720A (PHY addr 1,
cristal 25 MHz + salida 50 MHz), HAL de STM32CubeF4, FreeRTOS 10.3.1,
LwIP 2.2.x (middleware ST), arm-none-eabi-gcc 14.2.1, pyOCD 0.47.0 y
`dfu-util` 0.11.

## Hardware y cableado

- Placa **Black F407VE** (STM32F407VET6: 512 KB flash, 128 KB SRAM + 64 KB CCM).
- Módulo **LAN8720A** (2×6 pines, con RJ45 y transformadores).
- Sonda CMSIS-DAP (para SWD) o el propio USB de la placa para DFU.
- Cable USB de datos.

| Módulo LAN8720A | Pin STM32F407 | Señal RMII |
|---|---|---|
| `TX-EN` | **PB11** | `ETH_RMII_TX_EN` |
| `TX0` | **PB12** | `ETH_RMII_TXD0` |
| `TX1` | **PB13** | `ETH_RMII_TXD1` |
| `RX0` | **PC4** | `ETH_RMII_RXD0` |
| `RX1` | **PC5** | `ETH_RMII_RXD1` |
| `CRS` | **PA7** | `ETH_RMII_CRS_DV` |
| `nINT/REFCLK` | **PA1** | `ETH_RMII_REF_CLK` (50 MHz del PHY) |
| `MDIO` | **PA2** | MDIO |
| `MDC` | **PC1** | MDC |
| `VCC` | **3V3** | alimentación |
| `GND` | **GND** | masa común |
| `NC` | — | sin conectar |

Notas:

- El pin `nINT/REFCLK` debe entregar **50 MHz** al F407 (los módulos habituales
  con cristal de 25 MHz vienen en modo REF_CLK Out).
- **PA7 es también el LED D3** (R14 + LED a 3V3): conviene quitar R14 o asumir
  que el LED parpadeará con la actividad.
- PB12, PB13 y PC5 van también al conector TFT: no usar el TFT a la vez.
- El módulo de referencia responde en **PHY addr 1** (`PHYID1=0x0007`,
  `PHYID2=0xC0F1`). Está definido en `include/app_config.h` como
  `APP_PHY_ADDRESS`.

### Galería

| | |
|---|---|
| <img src="docs/images/board-f407ve-connected.jpg" width="320" alt="Black F407VE con LAN8720A cableado"> | <img src="docs/images/lan8720a-module.jpg" width="320" alt="Módulo LAN8720A con cable Ethernet"> |
| *Black F407VE con el LAN8720A cableado* | *Módulo LAN8720A con el cable de red conectado* |
| <img src="docs/images/setup-overview.jpg" width="320" alt="Vista general del montaje"> | <img src="docs/images/setup-overview-2.jpg" width="320" alt="Vista general del montaje con sonda CMSIS-DAP"> |
| *Montaje completo* | *Otra vista del montaje* |
| <img src="docs/images/cmsis-dap-probe.jpg" width="320" alt="Sonda CMSIS-DAP"> | <img src="docs/images/board-f407ve-jtag.jpg" width="320" alt="Black F407VE con cable plano conectado"> |
| *Sonda CMSIS-DAP "Keil ULINK2 CMSIS-DAP"* | *Black F407VE con el cable plano SWD/JTAG* |

## Arquitectura FreeRTOS

| Tarea | Prioridad FreeRTOS | Stack | Función |
|---|---|---|---|
| `EthIf` | 6 (`osPriorityRealtime`) | 512 palabras | Espera el semáforo de RX del ETH DMA y entrega los pbuf a LwIP |
| `TCP/IP` | 5 (`osPriorityHigh`) | 1000 palabras | Hilo de la pila LwIP (`tcpip_thread`) creado por `tcpip_init()` |
| `http` | 3 | 1536 palabras | Servidor HTTP con netconn (dashboard + API) |
| `EthLink` | 3 (`osPriorityNormal`) | 256 palabras | Sondea el PHY cada 200 ms y actualiza enlace/velocidad/dúplex |
| `telemetry` | 2 | 512 palabras | Lee ADC interna (temp + VDDA) cada 500 ms y actualiza el snapshot con mutex |
| `led` | 1 | 256 palabras | Recibe el brillo por cola y aplica PWM en TIM3_CH1 (PA6) |
| `IDLE` | 0 | 128 palabras | Tarea idle de FreeRTOS |

Detalles de implementación:

- **Reloj**: 168 MHz desde HSI 16 MHz (`PLLM=16, PLLN=336, PLLP=2, PLLQ=7`),
  AHB 168 MHz, APB1 42 MHz (timers 84 MHz), APB2 84 MHz. No depende del cristal
  HSE de la placa.
- **HAL tick**: TIM6 a 1 kHz (`src/stm32f4xx_hal_timebase_tim.c`) para dejar el
  SysTick libre para FreeRTOS (`osSystickHandler`).
- **Ethernet**: HAL ETH API nueva (`HAL_ETH_Init`, `HAL_ETH_Start_IT`,
  `HAL_ETH_Transmit_IT`, `HAL_ETH_ReadData`), RX zero-copy con
  `LWIP_MEMPOOL` y semáforos; gestión del PHY con `HAL_ETH_ReadPHYRegister`
  (auto-negociación resuelta con `ANAR & ANLPAR`).
- **Memoria**: FreeRTOS `heap_4` de 32 KB; LwIP `MEM_SIZE` 16 KB; pool de RX
  12 × ~1.5 KB; en total **~88 KB de RAM (67 %)** y **~83 KB de flash (16 %)**.
- **CPU de tareas**: `configGENERATE_RUN_TIME_STATS=1` usando `DWT->CYCCNT`
  (168 MHz). `/api/tasks` calcula el % como delta entre dos llamadas, para que
  el wrap de 32 bits del contador no afecte.
- **Dashboard**: `web/index.html` se convierte en array C en tiempo de build con
  `tools/embed_html.py` y se sirve desde flash.

## Compilar

Requisitos: `make`, `python3`, y `arm-none-eabi-gcc` (el Makefile usa el que
esté en `PATH` o, si no, el `xpack-arm-none-eabi-gcc` que instala el core
STM32duino en `~/.arduino15/packages/STMicroelectronics/tools/`; también se
puede forzar con `make ARM_GCC=/ruta/arm-none-eabi-gcc`).

```bash
make -j4
# -> build/firmware.elf, build/firmware.bin, build/firmware.map
```

## Grabar en la placa

### USB DFU (sin sonda)

En el header J3 de la placa las primeras filas son:

```
3V3  3V3
3V3  3V3
BT0  BT1
GND  GND
GND  GND
```

1. Puentea **BT0 ↔ 3V3** (el 3V3 inmediatamente encima, columna izquierda).
2. Puentea **BT1 ↔ GND** (el GND inmediatamente debajo, columna derecha).
3. Pulsa **RST** (o reconecta el USB): aparece `0483:df11` en `lsusb`.
4. Graba:

   ```bash
   make flash
   # equivale a: dfu-util -d 0483:df11 -a 0 -s 0x08000000 -D build/firmware.bin
   ```

5. Devuelve los jumpers a **BT0 ↔ GND** y **BT1 ↔ GND**, pulsa RST.

### SWD con pyOCD (CMSIS-DAP)

Con el cable plano conectado (cubriendo las 10 columnas del header JTAG, banda
roja a la izquierda):

```bash
make flash-pyocd
# pyocd flash --target stm32f407vetx build/firmware.elf
```

> Nota: con el clon CMSIS-DAP "Keil ULINK2" probado, la grabación por SWD era
> sensible al contacto del cable plano y OpenOCD fallaba con `CMSIS-DAP
> transfer count mismatch`; por eso se usa DFU o pyOCD. Con una sonda decente
> (ST-Link/J-Link) OpenOCD también sirve.

## Probar

La IP es **estática**: `192.168.1.177/24`, gateway `192.168.1.1` (se cambia en
`include/app_config.h`). Funciona tanto conectando el RJ45 directo al PC como
en una LAN `192.168.1.0/24` (router típico); no usa DHCP.

Cable directo al PC (NetworkManager):

```bash
nmcli connection modify "Conexión cableada 1" \
  ipv4.method manual ipv4.addresses 192.168.1.100/24 ipv4.never-default yes
nmcli connection up "Conexión cableada 1"
```

Pruebas:

```bash
ping 192.168.1.177
curl http://192.168.1.177/api/status
curl http://192.168.1.177/api/tasks
curl "http://192.168.1.177/api/led?b=50"
# abrir http://192.168.1.177/ en el navegador
```

Ejemplo de `/api/tasks`:

```json
[{"name":"http","state":"B","prio":3,"stack_free":4536,"cpu":0.0},
 {"name":"IDLE","state":"R","prio":0,"stack_free":428,"cpu":99.7},
 {"name":"TCP/IP","state":"B","prio":5,"stack_free":3508,"cpu":0.0},
 {"name":"EthIf","state":"B","prio":6,"stack_free":1756,"cpu":0.0},
 {"name":"EthLink","state":"B","prio":3,"stack_free":588,"cpu":0.0},
 {"name":"telemetry","state":"B","prio":2,"stack_free":1772,"cpu":0.0},
 {"name":"led","state":"B","prio":1,"stack_free":892,"cpu":0.0}]
```

Estados: `R` running/ready, `B` blocked, `S` suspended, `D` deleted.

## Estructura del proyecto

```
.
├── Makefile                 # build + flash (DFU/pyOCD)
├── linker.ld                # 512K flash / 128K RAM (CCMRAM reservada)
├── startup_stm32f407xx.s    # vectores + Reset_Handler
├── include/
│   ├── app_config.h         # MAC, IP, máscara, gateway, PHY addr, LED
│   ├── app.h
│   ├── http_server.h
│   ├── ethernetif.h
│   ├── FreeRTOSConfig.h
│   ├── lwipopts.h
│   ├── stm32f4xx_hal_conf.h
│   ├── stm32f4xx_it.h
│   └── main.h
├── src/
│   ├── main.c               # reloj 168 MHz, tcpip_init, netif, tareas
│   ├── app.c                # ADC temp/VDDA, PWM LED, JSON status/tasks, DWT stats
│   ├── http_server.c        # servidor HTTP netconn
│   ├── ethernetif.c         # netif LwIP + HAL ETH + PHY LAN8720A
│   ├── stm32f4xx_it.c       # SysTick -> FreeRTOS, ETH IRQ
│   ├── stm32f4xx_hal_timebase_tim.c  # HAL tick por TIM6
│   ├── system_stm32f4xx.c
│   ├── syscalls.c / sysmem.c
├── web/index.html           # dashboard (se embebe en flash al compilar)
├── tools/embed_html.py
├── third_party/             # CMSIS, HAL ST, FreeRTOS, LwIP (ver third_party/README.md)
└── docs/images/             # fotos y captura del dashboard
```

## Diferencias con la versión Arduino (`stm32f407-lan8720a`)

- No necesita parches del core STM32duino ni la librería STM32Ethernet: aquí se
  usa el HAL de ST directamente con LwIP + FreeRTOS.
- IP estática (la versión Arduino hacía DHCP con fallback a `.177`).
- No expone USB CDC (`Serial`); el USB de la placa solo se usa para alimentación
  y DFU.
- El dashboard añade la tabla de tareas FreeRTOS y `/api/tasks`.

## Troubleshooting

| Síntoma | Causa / solución |
|---|---|
| `lsusb` no muestra `0483:df11` | Jumpers mal colocados: BT0↔3V3 (fila superior) y BT1↔GND (fila inferior); después RST o reconectar USB. |
| Enlace 100 Mbps con el PC pero no hay ping | PHY address incorrecto (debe ser 1 en `include/app_config.h`), o IP del PC fuera de `192.168.1.0/24`. |
| Link down o `Link: OFF` | Módulo sin 3,3 V/GND, sin 50 MHz en `nINT/REFCLK`, o `CRS` cargado por el LED D3 (quita R14). |
| SWD no conecta (`SWDIO/TMS = 0`, `cannot read IDR`) | Cable plano del ULINK desplazado/mal asentado (debe cubrir las 10 columnas, banda roja a la izquierda). Alternativa: grabar por DFU. |
| `/api/led` no cambia el LED | El LED D2 (PA6) es activo a bajo; b=100 lo enciende, b=0 lo apaga. D3 (PA7) está ocupado por `CRS_DV`. |
| Valores raros de temperatura/VDDA | El sketch usa `TS_CAL1/2` y `VREFINT_CAL` de system memory y compensa VDDA; con HSI 16 MHz y VDDA≈3,3 V la temp. ronda 30–35 °C. |
| Quiero más RAM | 88 KB de 128 KB usados; ajusta `configTOTAL_HEAP_SIZE`, `MEM_SIZE` y `PBUF_POOL_SIZE` si añades tareas/buffers. |

## Referencias

- [STM32F4xx HAL Driver](https://github.com/STMicroelectronics/stm32f4xx_hal_driver)
- [FreeRTOS Kernel](https://www.freertos.org/)
- [LwIP](https://savannah.nongnu.org/projects/lwip/)
- [pyOCD](https://github.com/pyocd/pyOCD)
- [Placa Black F407VE](https://github.com/mcauser/BLACK_F407VE)

## Licencia

MIT para el código y la documentación de este proyecto — ver `LICENSE`.
Los componentes de `third_party/` conservan sus licencias originales (ver
`third_party/README.md`).
