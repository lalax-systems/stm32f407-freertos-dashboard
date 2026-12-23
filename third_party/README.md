# Third-party components

These sources are vendored copies (only the files required to build) taken from
the STM32CubeF4 ecosystem. They keep their original licenses.

| Component | Origin | Version / commit | License |
|---|---|---|---|
| CMSIS Core headers | `STM32CubeF4/Drivers/CMSIS/Include` | CubeF4 master | Apache-2.0 (`CMSIS/LICENSE.txt`) |
| CMSIS STM32F4 device headers | `STMicroelectronics/cmsis_device_f4` | `8c79dcf2f1d866d139a5d66240083ae6194b6dd1` | Apache-2.0 (`CMSIS/Device/ST/STM32F4xx/LICENSE.md`) |
| STM32F4xx HAL Driver | `STMicroelectronics/stm32f4xx_hal_driver` | `fc6e7d820491b7bd42758024cdf07902caf4a9f8` | BSD-3-Clause (`STM32F4xx_HAL_Driver/LICENSE.md`) |
| FreeRTOS Kernel | `STMicroelectronics/stm32-mw-freertos` (FreeRTOS V10.3.1) | `f2151d03ba7ce38df6c7e191a2624592b8120769` | MIT (`FreeRTOS/LICENSE.md`) |
| LwIP (ST middleware) | `STMicroelectronics/stm32-mw-lwip` | `a2e5da492b892682577f1fa95557f324375982eb` | BSD-style (`lwip/COPYING`, `lwip/LICENSE.md`) |

Project-specific code, linker script, startup, dashboard and docs are under the
MIT license (see `../LICENSE`).
