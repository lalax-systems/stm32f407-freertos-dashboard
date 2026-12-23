# STM32F407 + LAN8720A — Real-time dashboard on FreeRTOS + LwIP

Real-time web server for the **MCUDev Black F407VE** (STM32F407VET6) board
with a **LAN8720A** Ethernet module over RMII, built on **STM32 HAL +
FreeRTOS V10.3.1 + LwIP (netconn)** instead of STM32duino.

It is the RTOS evolution of
[stm32f407-lan8720a](https://github.com/lalax-systems/stm32f407-lan8720a):
same hardware and dashboard, now with FreeRTOS tasks and a live view of the
scheduler (tasks, priorities, free stack and CPU%) served by the board itself.

![FreeRTOS dashboard served by the board](docs/images/dashboard.png)

## Features

- FreeRTOS (`heap_4`, Cortex-M4F port) tasks: `EthIf`, `TCP/IP`, `EthLink`,
  `http`, `telemetry`, `led` and `IDLE`.
- LwIP with the **netconn** API and a FreeRTOS `sys_arch`.
- Self-contained web dashboard (HTML/CSS/JS embedded in flash) refreshing every
  second: network, internal chip temperature, VDDA, uptime, request counter,
  latency, UID/flash/device ID, PWM LED D2 control and a **FreeRTOS task table**.
- JSON API:
  - `GET /api/status` — general status (same fields as the Arduino version).
  - `GET /api/tasks` — task name, state, priority, free stack (bytes), CPU%
    (delta calculated with the DWT cycle counter).
  - `GET /api/led?b=0..100` — LED D2 PWM brightness (`on=1`/`on=0` accepted).
- New HAL ETH API + PHY **LAN8720A at address 1**, auto-negotiation and
  speed/duplex resolution, RMII pins for the Black F407VE.
- Register-level internal ADC telemetry (`ATEMP`, `AVREF`, `VREFINT`,
  `TS_CAL1/2`) and TIM3 PWM for LED D2.
- Makefile using `arm-none-eabi-gcc` (auto-detects the xpack toolchain from
  STM32duino if not in `PATH`), Python HTML embedding, DFU and pyOCD flash
  targets.

Tested with: STM32F407VET6 (Black F407VE), LAN8720A module (PHY addr 1,
25 MHz crystal + 50 MHz REFCLK output), STM32CubeF4 HAL, FreeRTOS 10.3.1,
LwIP 2.2.x (ST middleware), arm-none-eabi-gcc 14.2.1, pyOCD 0.47.0 and
`dfu-util` 0.11.

## Wiring

| LAN8720A module | STM32F407 | RMII signal |
|---|---|---|
| TX-EN | PB11 | ETH_RMII_TX_EN |
| TX0 | PB12 | ETH_RMII_TXD0 |
| TX1 | PB13 | ETH_RMII_TXD1 |
| RX0 | PC4 | ETH_RMII_RXD0 |
| RX1 | PC5 | ETH_RMII_RXD1 |
| CRS | PA7 | ETH_RMII_CRS_DV (shared with LED D3, remove R14) |
| nINT/REFCLK | PA1 | ETH_RMII_REF_CLK (50 MHz output from PHY) |
| MDIO | PA2 | MDIO |
| MDC | PC1 | MDC |
| VCC | 3V3 | power |
| GND | GND | common ground |
| NC | — | not connected |

PB12/PB13/PC5 also go to the TFT connector (don't use the TFT simultaneously).
The module must output 50 MHz on `nINT/REFCLK`. The tested module answers at
**PHY address 1** (`APP_PHY_ADDRESS` in `include/app_config.h`).

## Tasks and memory

| Task | FreeRTOS prio | Stack | Role |
|---|---|---|---|
| `EthIf` | 6 (`osPriorityRealtime`) | 512 words | Waits for ETH RX semaphore, feeds pbufs to LwIP |
| `TCP/IP` | 5 (`osPriorityHigh`) | 1000 words | LwIP `tcpip_thread` |
| `http` | 3 | 1536 words | netconn HTTP server (dashboard + API) |
| `EthLink` | 3 | 256 words | Polls PHY link each 200 ms, updates netif/MAC |
| `telemetry` | 2 | 512 words | Reads internal temp/VDDA ADC every 500 ms (mutex-protected snapshot) |
| `led` | 1 | 256 words | Receives brightness from a queue, writes TIM3 CCR1 |
| `IDLE` | 0 | 128 words | FreeRTOS idle task |

- Clock: 168 MHz from HSI 16 MHz (`PLLM=16, PLLN=336, PLLP=2, PLLQ=7`), AHB 168,
  APB1 42 (timers 84), APB2 84 MHz; no dependency on the HSE crystal.
- HAL tick via TIM6 (`src/stm32f4xx_hal_timebase_tim.c`), SysTick for FreeRTOS.
- Memory: FreeRTOS heap 32 KB, LwIP `MEM_SIZE` 16 KB, 12 zero-copy RX buffers;
  ~88 KB RAM (67%) and ~83 KB flash (16%).
- CPU%: `configGENERATE_RUN_TIME_STATS=1` with `DWT->CYCCNT`; `/api/tasks`
  computes the percentage as a delta between calls (wrap-safe).
- The dashboard is `web/index.html`, converted to a C array at build time by
  `tools/embed_html.py`.

## Build

```bash
make -j4
# -> build/firmware.elf, build/firmware.bin, build/firmware.map
```

Requirements: `make`, `python3` and `arm-none-eabi-gcc` (or let the Makefile
find the xpack toolchain installed by STM32duino under
`~/.arduino15/packages/STMicroelectronics/tools/`; override with
`make ARM_GCC=/path/to/arm-none-eabi-gcc`).

## Flash

### USB DFU (no probe)

On header J3 the first rows are:

```
3V3  3V3
3V3  3V3
BT0  BT1
GND  GND
GND  GND
```

1. Jumper **BT0 ↔ 3V3** (the 3V3 row right above) and **BT1 ↔ GND** (the GND
   row right below).
2. Press **RST** (or reconnect USB): the board enumerates as `0483:df11`.
3. Flash with `make flash` (`dfu-util -d 0483:df11 -a 0 -s 0x08000000 -D build/firmware.bin`).
4. Put the jumpers back to **BT0/BT1 ↔ GND** and press RST.

### SWD with pyOCD

`make flash-pyocd` (target `stm32f407vetx`) with a CMSIS-DAP probe. Note: with
the tested "Keil ULINK2 CMSIS-DAP" clone, flashing reliability depended on the
flat cable contact and OpenOCD failed with `CMSIS-DAP transfer count mismatch`;
DFU or pyOCD are recommended.

## Test

Static IP **192.168.1.177/24**, gateway 192.168.1.1 (edit in
`include/app_config.h`). Works both with a direct PC link and on a
`192.168.1.0/24` LAN; DHCP is not used.

Direct PC link (NetworkManager):

```bash
nmcli connection modify "Conexión cableada 1" \
  ipv4.method manual ipv4.addresses 192.168.1.100/24 ipv4.never-default yes
nmcli connection up "Conexión cableada 1"
```

```bash
ping 192.168.1.177
curl http://192.168.1.177/api/status
curl http://192.168.1.177/api/tasks
curl "http://192.168.1.177/api/led?b=50"
```

Task states: `R` running/ready, `B` blocked, `S` suspended, `D` deleted.

## Project layout

```
├── Makefile / linker.ld / startup_stm32f407xx.s
├── include/        app_config.h, app.h, http_server.h, ethernetif.h,
│                   FreeRTOSConfig.h, lwipopts.h, stm32f4xx_hal_conf.h, ...
├── src/            main.c, app.c, http_server.c, ethernetif.c,
│                   stm32f4xx_it.c, stm32f4xx_hal_timebase_tim.c, ...
├── web/index.html  dashboard source
├── tools/embed_html.py
├── third_party/    CMSIS, STM32F4xx HAL, FreeRTOS, LwIP (licenses included)
└── docs/images/    setup photos and dashboard screenshot
```

## Differences from the Arduino version

- No STM32duino core patches or STM32Ethernet library; straight ST HAL + LwIP +
  FreeRTOS.
- Static IP instead of DHCP with fallback.
- No USB CDC serial output (USB is used for power and DFU only).
- Adds the FreeRTOS task table and `/api/tasks`.

## Troubleshooting

- No `0483:df11`: wrong jumper rows; check BT0↔3V3 above and BT1↔GND below,
  then reset.
- Link 100 Mbps but no ping: PHY address must be 1, PC IP must be in
  `192.168.1.0/24`.
- Link down: check 3.3 V/GND on the module, 50 MHz on `nINT/REFCLK`, and LED D3
  loading on PA7 (remove R14).
- SWD `SWDIO/TMS = 0` / `cannot read IDR`: the ribbon is misaligned (must cover
  all 10 columns, red stripe on the left); flash via DFU alternatively.

## License

MIT for this project's code and docs (see `LICENSE`). Vendored components keep
their original licenses (see `third_party/README.md`).
