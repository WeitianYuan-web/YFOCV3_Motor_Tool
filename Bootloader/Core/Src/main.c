/**
 * @file    main.c
 * @brief   Bootloader：USART2 IAP，空闲超时后跳转应用
 */
#include "main.h"
#include "gpio.h"
#include "usart.h"
#include "phy_uart.h"
#include "transport.h"
#include "protocol.h"
#include "boot_jump.h"
#include "boot_iap_request.h"

static void SystemClock_Config(void);

/** @brief 无 UART 活动超过该时间且应用有效则跳转（毫秒） */
#define BOOT_SILENCE_JUMP_MS 5000U

int main(void)
{
  HAL_Init();
  SystemClock_Config();
  MX_GPIO_Init();
  MX_USART2_UART_Init();
  Transport_Init();
  Phy_Uart_Init();

  (void)BootIapRequest_ConsumeIfPending();

  uint32_t last_rx_ms = HAL_GetTick();

  for (;;) {
    uint8_t b;
    while (Phy_Uart_RxPop(&b) != 0) {
      Transport_RxFeedByte(b);
      last_rx_ms = HAL_GetTick();
    }
    if ((BootIapRequest_SilenceJumpSuppressed() == 0U) && (Protocol_IsBootloaderIapSessionActive() == 0U) &&
        (Boot_AppImageLooksValid() != 0)) {
      if ((HAL_GetTick() - last_rx_ms) >= BOOT_SILENCE_JUMP_MS) {
        Boot_JumpToApplication();
      }
    }
  }
}

static void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1_BOOST);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = RCC_PLLM_DIV4;
  RCC_OscInitStruct.PLL.PLLN = 85;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = RCC_PLLQ_DIV2;
  RCC_OscInitStruct.PLL.PLLR = RCC_PLLR_DIV2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK) {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_4) != HAL_OK) {
    Error_Handler();
  }
}

void Error_Handler(void)
{
  __disable_irq();
  while (1) {
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  (void)file;
  (void)line;
}
#endif
