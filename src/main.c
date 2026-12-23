#include "main.h"
#include "app.h"
#include "ethernetif.h"
#include "http_server.h"

#include "FreeRTOS.h"
#include "task.h"
#include "cmsis_os.h"

#include "lwip/netif.h"
#include "lwip/tcpip.h"
#include "lwip/ip_addr.h"

struct netif gnetif;

static void SystemClock_Config(void);
static void Error_Handler(void);

static void Error_Handler(void)
{
  taskDISABLE_INTERRUPTS();
  for (;;) {
  }
}

/* 168 MHz from HSI 16 MHz: PLLM=16, PLLN=336, PLLP=2, PLLQ=7 */
static void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16U;
  RCC_OscInitStruct.PLL.PLLN = 336U;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 7U;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                                RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4; /* 42 MHz */
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2; /* 84 MHz */
  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK) {
    Error_Handler();
  }
}

static void start_task(void *argument)
{
  (void)argument;

  /* Start the LwIP TCP/IP stack thread */
  tcpip_init(NULL, NULL);

  ip_addr_t ipaddr;
  ip_addr_t netmask;
  ip_addr_t gw;
  IP_ADDR4(&ipaddr, APP_IP_ADDR0, APP_IP_ADDR1, APP_IP_ADDR2, APP_IP_ADDR3);
  IP_ADDR4(&netmask, APP_NETMASK_ADDR0, APP_NETMASK_ADDR1,
           APP_NETMASK_ADDR2, APP_NETMASK_ADDR3);
  IP_ADDR4(&gw, APP_GW_ADDR0, APP_GW_ADDR1, APP_GW_ADDR2, APP_GW_ADDR3);

  netif_add(&gnetif, &ipaddr, &netmask, &gw, NULL, &ethernetif_init, &tcpip_input);
  netif_set_default(&gnetif);

#if LWIP_NETIF_LINK_CALLBACK
  osThreadDef(EthLink, ethernet_link_thread, osPriorityNormal, 0,
              configMINIMAL_STACK_SIZE * 2);
  osThreadCreate(osThread(EthLink), &gnetif);
#endif

  app_start_tasks();

  vTaskDelete(NULL);
}

int main(void)
{
  HAL_Init();
  SystemClock_Config();

  app_runtime_stats_init();
  app_init();

  if (xTaskCreate(start_task, "start", 512, NULL, 2, NULL) != pdPASS) {
    Error_Handler();
  }

  vTaskStartScheduler();

  for (;;) {
  }
}
