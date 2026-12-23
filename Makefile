# STM32F407VET6 (Black F407VE) + LAN8720A — FreeRTOS + LwIP dashboard
# Build: arm-none-eabi-gcc (xpack toolchain bundled with STM32duino is autodetected)

ARM_GCC ?= $(shell command -v arm-none-eabi-gcc 2>/dev/null || \
	ls -d $$HOME/.arduino15/packages/STMicroelectronics/tools/xpack-arm-none-eabi-gcc/*/bin/arm-none-eabi-gcc 2>/dev/null | tail -1)

ifeq ($(ARM_GCC),)
$(error arm-none-eabi-gcc not found; set ARM_GCC=/path/to/arm-none-eabi-gcc)
endif

BIN_DIR := $(dir $(ARM_GCC))
CC := $(ARM_GCC)
OBJCOPY := $(BIN_DIR)arm-none-eabi-objcopy
SIZE := $(BIN_DIR)arm-none-eabi-size

BUILD := build
TARGET := $(BUILD)/firmware

PYTHON ?= python3
DFU_UTIL ?= $(shell command -v dfu-util 2>/dev/null || echo $(HOME)/.arduino15/packages/arduino/tools/dfu-util/0.11.0-arduino5/dfu-util)
PYOCD ?= $(shell command -v pyocd 2>/dev/null || echo $(HOME)/.local/share/pyocd-venv/bin/pyocd)
PYOCD_TARGET ?= stm32f407vetx

MCU_FLAGS := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS := -DUSE_HAL_DRIVER -DSTM32F407xx
INC := \
	-Iinclude \
	-Ithird_party/CMSIS/Include \
	-Ithird_party/CMSIS/Device/ST/STM32F4xx/Include \
	-Ithird_party/STM32F4xx_HAL_Driver/Inc \
	-Ithird_party/FreeRTOS/Source/include \
	-Ithird_party/FreeRTOS/Source/portable/GCC/ARM_CM4F \
	-Ithird_party/FreeRTOS/Source/CMSIS_RTOS \
	-Ithird_party/lwip/src/include \
	-Ithird_party/lwip/system \
	-Ithird_party/lwip/system/arch \
	-Ithird_party/lwip \
	-I$(BUILD)

CFLAGS := $(MCU_FLAGS) $(DEFS) $(INC) -O2 -g3 -std=gnu11 \
	-ffunction-sections -fdata-sections -fno-common \
	-Wall -Wextra -Wno-unused-parameter -Wno-unused-variable -Wno-unused-function \
	-Wno-missing-field-initializers
ASFLAGS := $(MCU_FLAGS) -x assembler-with-cpp
LDFLAGS := $(MCU_FLAGS) -T linker.ld \
	--specs=nano.specs --specs=nosys.specs \
	-Wl,--gc-sections -Wl,-Map=$(TARGET).map -Wl,--print-memory-usage
LDLIBS := -lc -lm

APP_SRCS := \
	src/main.c \
	src/app.c \
	src/http_server.c \
	src/ethernetif.c \
	src/stm32f4xx_it.c \
	src/stm32f4xx_hal_timebase_tim.c \
	src/system_stm32f4xx.c \
	src/syscalls.c \
	src/sysmem.c

HAL_SRCS := \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_cortex.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc_ex.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_gpio.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_eth.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_dma.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_dma_ex.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_pwr.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_pwr_ex.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim_ex.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_flash.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_flash_ex.c \
	third_party/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_exti.c

RTOS_SRCS := \
	third_party/FreeRTOS/Source/tasks.c \
	third_party/FreeRTOS/Source/queue.c \
	third_party/FreeRTOS/Source/list.c \
	third_party/FreeRTOS/Source/timers.c \
	third_party/FreeRTOS/Source/event_groups.c \
	third_party/FreeRTOS/Source/stream_buffer.c \
	third_party/FreeRTOS/Source/portable/GCC/ARM_CM4F/port.c \
	third_party/FreeRTOS/Source/portable/MemMang/heap_4.c \
	third_party/FreeRTOS/Source/CMSIS_RTOS/cmsis_os.c

LWIP_SRCS := \
	third_party/lwip/src/core/init.c \
	third_party/lwip/src/core/def.c \
	third_party/lwip/src/core/dns.c \
	third_party/lwip/src/core/inet_chksum.c \
	third_party/lwip/src/core/ip.c \
	third_party/lwip/src/core/mem.c \
	third_party/lwip/src/core/memp.c \
	third_party/lwip/src/core/netif.c \
	third_party/lwip/src/core/pbuf.c \
	third_party/lwip/src/core/raw.c \
	third_party/lwip/src/core/stats.c \
	third_party/lwip/src/core/sys.c \
	third_party/lwip/src/core/altcp.c \
	third_party/lwip/src/core/altcp_alloc.c \
	third_party/lwip/src/core/altcp_tcp.c \
	third_party/lwip/src/core/tcp.c \
	third_party/lwip/src/core/tcp_in.c \
	third_party/lwip/src/core/tcp_out.c \
	third_party/lwip/src/core/timeouts.c \
	third_party/lwip/src/core/udp.c \
	third_party/lwip/src/core/ipv4/etharp.c \
	third_party/lwip/src/core/ipv4/icmp.c \
	third_party/lwip/src/core/ipv4/igmp.c \
	third_party/lwip/src/core/ipv4/ip4.c \
	third_party/lwip/src/core/ipv4/ip4_addr.c \
	third_party/lwip/src/core/ipv4/ip4_frag.c \
	third_party/lwip/src/api/api_lib.c \
	third_party/lwip/src/api/api_msg.c \
	third_party/lwip/src/api/err.c \
	third_party/lwip/src/api/if_api.c \
	third_party/lwip/src/api/netbuf.c \
	third_party/lwip/src/api/netdb.c \
	third_party/lwip/src/api/netifapi.c \
	third_party/lwip/src/api/sockets.c \
	third_party/lwip/src/api/tcpip.c \
	third_party/lwip/src/netif/ethernet.c \
	third_party/lwip/system/OS/sys_arch.c

C_SRCS := $(APP_SRCS) $(HAL_SRCS) $(RTOS_SRCS) $(LWIP_SRCS) $(BUILD)/dashboard_html.c
ASM_SRCS := startup_stm32f407xx.s

OBJS := $(patsubst %.c,$(BUILD)/%.o,$(C_SRCS)) $(BUILD)/startup.o

all: $(TARGET).elf $(TARGET).bin

$(BUILD)/dashboard_html.c: web/index.html tools/embed_html.py | $(BUILD)
	$(PYTHON) tools/embed_html.py web/index.html $(BUILD)/dashboard_html.c $(BUILD)/dashboard_html.h

$(BUILD)/dashboard_html.h: $(BUILD)/dashboard_html.c ;

$(BUILD)/startup.o: startup_stm32f407xx.s | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) $(ASFLAGS) -c $< -o $@

$(BUILD)/%.o: %.c $(BUILD)/dashboard_html.h | $(BUILD)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS) linker.ld
	$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) -o $@
	$(SIZE) $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(BUILD):
	@mkdir -p $(BUILD)

# Flash via USB DFU (BOOT0=1 / BT0->3V3, BOOT1=0 / BT1->GND; board enumerates as 0483:df11)
flash: $(TARGET).bin
	$(DFU_UTIL) -d 0483:df11 -a 0 -s 0x08000000 -D $<

# Flash via SWD with pyOCD (CMSIS-DAP probe)
flash-pyocd: $(TARGET).elf
	$(PYOCD) flash --target $(PYOCD_TARGET) $<

clean:
	rm -rf $(BUILD)

.PHONY: all flash flash-pyocd clean
