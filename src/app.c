#include "app.h"
#include "app_config.h"
#include "http_server.h"

#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#include "lwip/netif.h"
#include "lwip/ip_addr.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

extern struct netif gnetif;

#define TASK_LIST_MAX 16

static QueueHandle_t led_queue;
static SemaphoreHandle_t telemetry_mutex;
static app_telemetry_t telemetry_snapshot;
static volatile uint8_t led_brightness = 0;
static volatile uint32_t request_counter = 0;

static char uid_str[25];
static uint16_t flash_kb = 0;
static uint16_t device_id = 0;

/* Previous task runtime sample for delta-based CPU usage */
static TaskHandle_t prev_handles[TASK_LIST_MAX];
static uint32_t prev_runtime[TASK_LIST_MAX];
static uint32_t prev_total_runtime = 0;
static int prev_count = 0;

static void formatFixed(char *out, size_t out_size, float value, int decimals)
{
  int32_t scale = 1;
  for (int i = 0; i < decimals; i++) {
    scale *= 10;
  }
  int32_t scaled = (int32_t)(value * (float)scale + (value >= 0.0f ? 0.5f : -0.5f));
  bool neg = scaled < 0;
  if (neg) {
    scaled = -scaled;
  }
  int32_t whole = scaled / scale;
  int32_t frac = scaled % scale;
  snprintf(out, out_size, "%s%ld.%0*ld", neg ? "-" : "", (long)whole, decimals, (long)frac);
}

/* -------------------------------------------------------------------------- */
/*                            ADC: temp + VDDA                                 */
/* -------------------------------------------------------------------------- */

static void adc_internal_init(void)
{
  __HAL_RCC_ADC1_CLK_ENABLE();

  /* ADC clock = PCLK2 / 4 = 21 MHz (PCLK2 = 84 MHz), 12-bit, internal
   * temperature sensor + VREFINT paths enabled. */
  ADC->CCR = (ADC->CCR & ~ADC_CCR_ADCPRE) | ADC_CCR_ADCPRE_0 | ADC_CCR_TSVREFE;
  ADC1->CR1 = 0;
  ADC1->CR2 = 0;

  /* 480 cycles sample time for channels 16, 17 and 18 */
  ADC1->SMPR1 = (7U << 18) | (7U << 21) | (7U << 24);
  ADC1->SQR1 = 0;
  ADC1->SQR2 = 0;
  ADC1->SQR3 = 0;

  ADC1->CR2 |= ADC_CR2_ADON;
  for (volatile uint32_t i = 0; i < 20000U; i++) {
  }
}

static uint16_t adc_read_channel(uint32_t channel)
{
  ADC1->SQR3 = channel & 0x1FU;
  ADC1->SR = 0;
  ADC1->CR2 |= ADC_CR2_SWSTART;

  uint32_t timeout = 1000000U;
  while (((ADC1->SR & ADC_SR_EOC) == 0U) && (timeout-- > 0U)) {
  }
  return (uint16_t)(ADC1->DR & 0x0FFFU);
}

static float read_vdda_and_temp(float *vdda_out)
{
  uint32_t vref_sum = 0;
  uint32_t temp_sum = 0;

  for (int i = 0; i < 8; i++) {
    vref_sum += adc_read_channel(17); /* VREFINT */
    temp_sum += adc_read_channel(16); /* temperature sensor */
  }

  float raw_vref = (float)vref_sum / 8.0f;
  float raw_temp = (float)temp_sum / 8.0f;
  if (raw_vref <= 0.0f) {
    raw_vref = 1.0f;
  }

  const uint16_t cal_vref = *(const volatile uint16_t *)0x1FFF7A2AU;
  const uint16_t cal_t1 = *(const volatile uint16_t *)0x1FFF7A2CU;
  const uint16_t cal_t2 = *(const volatile uint16_t *)0x1FFF7A2EU;
  uint16_t vref_cal = (cal_vref == 0U || cal_vref == 0xFFFFU) ? 1520U : cal_vref;

  float vdda = 3.3f * (float)vref_cal / raw_vref;
  if (vdda_out != NULL) {
    *vdda_out = vdda;
  }

  if (cal_t1 != 0xFFFFU && cal_t2 != 0xFFFFU && cal_t2 > cal_t1) {
    float raw_corr = raw_temp * (float)vref_cal / raw_vref;
    return 30.0f + (raw_corr - (float)cal_t1) * 80.0f / (float)(cal_t2 - cal_t1);
  }

  float vsense = raw_temp * vdda / 4095.0f;
  return (0.76f - vsense) / 0.0025f + 25.0f;
}

static void telemetry_task(void *argument)
{
  (void)argument;

  /* Let the temperature sensor / VREFINT settle */
  vTaskDelay(pdMS_TO_TICKS(200));

  for (;;) {
    float vdda = 0.0f;
    float temp = read_vdda_and_temp(&vdda);

    xSemaphoreTake(telemetry_mutex, portMAX_DELAY);
    telemetry_snapshot.temp_c = temp;
    telemetry_snapshot.vdda_v = vdda;
    xSemaphoreGive(telemetry_mutex);

    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

void app_get_telemetry(app_telemetry_t *out)
{
  if (out == NULL) {
    return;
  }
  xSemaphoreTake(telemetry_mutex, portMAX_DELAY);
  *out = telemetry_snapshot;
  xSemaphoreGive(telemetry_mutex);
}

/* -------------------------------------------------------------------------- */
/*                      LED D2 PWM on PA6 / TIM3_CH1                           */
/* -------------------------------------------------------------------------- */

static void led_pwm_init(void)
{
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_TIM3_CLK_ENABLE();

  GPIO_InitTypeDef gpio = {0};
  gpio.Pin = APP_LED_PIN;
  gpio.Mode = GPIO_MODE_AF_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_HIGH;
  gpio.Alternate = GPIO_AF2_TIM3;
  HAL_GPIO_Init(APP_LED_PORT, &gpio);

  /* TIM3 is on APB1: PCLK1 = 42 MHz -> timer clock = 84 MHz.
   * PSC = 83 -> 1 MHz, ARR = 999 -> 1 kHz PWM. */
  TIM3->CR1 = 0;
  TIM3->PSC = 83U;
  TIM3->ARR = 999U;
  TIM3->CCMR1 = (6U << 4) | (1U << 3); /* PWM mode 1 + OC1PE */
  TIM3->CCR1 = 1000U;                  /* 100% high = LED off (active low) */
  TIM3->CCER = 1U;                     /* CC1E */
  TIM3->EGR = 1U;                      /* UG: load PSC/ARR */
  TIM3->CR1 |= (1U << 7);              /* ARPE */
  TIM3->CR1 |= 1U;                     /* CEN */
}

static void led_task(void *argument)
{
  (void)argument;

  for (;;) {
    uint8_t brightness = 0;
    if (xQueueReceive(led_queue, &brightness, portMAX_DELAY) == pdTRUE) {
      if (brightness > 100U) {
        brightness = 100U;
      }
      led_brightness = brightness;
      TIM3->CCR1 = (1000U * (100U - brightness)) / 100U;
    }
  }
}

void app_led_set_brightness(int brightness)
{
  if (brightness < 0) {
    brightness = 0;
  } else if (brightness > 100) {
    brightness = 100;
  }
  uint8_t value = (uint8_t)brightness;
  led_brightness = value;
  if (led_queue != NULL) {
    (void)xQueueOverwrite(led_queue, &value);
  }
}

int app_led_get_brightness(void)
{
  return led_brightness;
}

/* -------------------------------------------------------------------------- */
/*                             Status / IDs                                   */
/* -------------------------------------------------------------------------- */

void app_requests_inc(void)
{
  request_counter++;
}

const char *app_uid_string(void)
{
  return uid_str;
}

uint16_t app_flash_kb(void)
{
  return flash_kb;
}

uint16_t app_device_id(void)
{
  return device_id;
}

uint32_t app_uptime_ms(void)
{
  return HAL_GetTick();
}

static void read_chip_ids(void)
{
  uint32_t uid0 = *(const volatile uint32_t *)0x1FFF7A10U;
  uint32_t uid1 = *(const volatile uint32_t *)0x1FFF7A14U;
  uint32_t uid2 = *(const volatile uint32_t *)0x1FFF7A18U;

  snprintf(uid_str, sizeof(uid_str), "%08lX%08lX%08lX",
           (unsigned long)uid0, (unsigned long)uid1, (unsigned long)uid2);

  flash_kb = *(const volatile uint16_t *)0x1FFF7A22U;
  device_id = (uint16_t)(*(const volatile uint32_t *)0xE0042000U & 0x0FFFU);
}

size_t app_build_status_json(char *buf, size_t buf_size)
{
  app_telemetry_t telemetry;
  app_get_telemetry(&telemetry);

  char temp_str[16];
  char vdda_str[16];
  formatFixed(temp_str, sizeof(temp_str), telemetry.temp_c, 1);
  formatFixed(vdda_str, sizeof(vdda_str), telemetry.vdda_v, 2);

  char ip_str[20];
  const char *ntoa = ipaddr_ntoa(&gnetif.ip_addr);
  snprintf(ip_str, sizeof(ip_str), "%s", ntoa != NULL ? ntoa : "0.0.0.0");

  int written = snprintf(
      buf, buf_size,
      "{\"ip\":\"%s\",\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\","
      "\"link\":%s,\"uptime_ms\":%lu,\"temp_c\":%s,\"vdda_v\":%s,"
      "\"led_brightness\":%d,\"requests\":%lu,\"uid\":\"%s\","
      "\"flash_kb\":%u,\"device_id\":\"%03X\"}",
      ip_str,
      gnetif.hwaddr[0], gnetif.hwaddr[1], gnetif.hwaddr[2],
      gnetif.hwaddr[3], gnetif.hwaddr[4], gnetif.hwaddr[5],
      netif_is_link_up(&gnetif) ? "true" : "false",
      (unsigned long)app_uptime_ms(), temp_str, vdda_str,
      app_led_get_brightness(), (unsigned long)request_counter, uid_str,
      flash_kb, device_id);

  if (written < 0) {
    return 0;
  }
  return ((size_t)written < buf_size) ? (size_t)written : (buf_size - 1);
}

size_t app_build_tasks_json(char *buf, size_t buf_size)
{
  TaskStatus_t tasks[TASK_LIST_MAX];
  uint32_t total_runtime = 0;

  UBaseType_t count = uxTaskGetSystemState(tasks, TASK_LIST_MAX, &total_runtime);
  if (count > TASK_LIST_MAX) {
    count = TASK_LIST_MAX;
  }

  uint32_t total_delta;
  if (prev_total_runtime == 0U) {
    total_delta = total_runtime;
  } else {
    total_delta = total_runtime - prev_total_runtime;
  }
  if (total_delta == 0U) {
    total_delta = 1U;
  }

  size_t off = 0;
  if (buf_size < 3) {
    return 0;
  }
  buf[off++] = '[';

  for (UBaseType_t i = 0; i < count; i++) {
    uint32_t task_delta = tasks[i].ulRunTimeCounter;
    for (int k = 0; k < prev_count; k++) {
      if (prev_handles[k] == tasks[i].xHandle) {
        task_delta = tasks[i].ulRunTimeCounter - prev_runtime[k];
        break;
      }
    }
    if (prev_total_runtime != 0U) {
      /* If the task was not seen in the previous sample, skip CPU estimate */
      bool found = false;
      for (int k = 0; k < prev_count; k++) {
        if (prev_handles[k] == tasks[i].xHandle) {
          found = true;
          break;
        }
      }
      if (!found) {
        task_delta = 0U;
      }
    }

    uint32_t permille = (uint32_t)(((uint64_t)task_delta * 1000ULL) / (uint64_t)total_delta);
    if (permille > 1000U) {
      permille = 1000U;
    }

    const char *state = "?";
    switch (tasks[i].eCurrentState) {
    case eRunning:
    case eReady:
      state = "R";
      break;
    case eBlocked:
      state = "B";
      break;
    case eSuspended:
      state = "S";
      break;
    case eDeleted:
      state = "D";
      break;
    default:
      break;
    }

    int written = snprintf(
        buf + off, buf_size - off,
        "%s{\"name\":\"%s\",\"state\":\"%s\",\"prio\":%u,"
        "\"stack_free\":%u,\"cpu\":%lu.%lu}",
        (i == 0) ? "" : ",", tasks[i].pcTaskName, state,
        (unsigned)tasks[i].uxCurrentPriority,
        (unsigned)(tasks[i].usStackHighWaterMark * sizeof(StackType_t)),
        (unsigned long)(permille / 10U), (unsigned long)(permille % 10U));

    if (written < 0 || (size_t)written >= (buf_size - off)) {
      /* Truncated: close array cleanly */
      if (off > 0 && buf[off - 1] != '[') {
        /* remove trailing comma if present */
        if (off < buf_size) {
          buf[off - 1] = ']';
          buf[off] = '\0';
          return off;
        }
      }
      break;
    }
    off += (size_t)written;
  }

  if (off + 1 < buf_size) {
    buf[off++] = ']';
    buf[off] = '\0';
  } else {
    buf[buf_size - 1] = '\0';
    off = buf_size - 1;
  }

  prev_count = 0;
  for (UBaseType_t i = 0; i < count && prev_count < TASK_LIST_MAX; i++) {
    prev_handles[prev_count] = tasks[i].xHandle;
    prev_runtime[prev_count] = tasks[i].ulRunTimeCounter;
    prev_count++;
  }
  prev_total_runtime = total_runtime;

  return off;
}

/* -------------------------------------------------------------------------- */
/*                        Runtime stats / task setup                          */
/* -------------------------------------------------------------------------- */

void app_runtime_stats_init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0U;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t app_runtime_stats_counter(void)
{
  return DWT->CYCCNT;
}

void app_init(void)
{
  led_queue = xQueueCreate(1, sizeof(uint8_t));
  telemetry_mutex = xSemaphoreCreateMutex();
  telemetry_snapshot.temp_c = 0.0f;
  telemetry_snapshot.vdda_v = 0.0f;

  read_chip_ids();
  led_pwm_init();
  adc_internal_init();
}

void app_start_tasks(void)
{
  xTaskCreate(led_task, "led", 256, NULL, 1, NULL);
  xTaskCreate(telemetry_task, "telemetry", 512, NULL, 2, NULL);
  xTaskCreate(http_server_task, "http", 1536, NULL, 3, NULL);
}
