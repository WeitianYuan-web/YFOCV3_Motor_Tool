/**
 * @file    comm_task.c
 * @brief   聚合 UART/RTT 字节流并驱动传输层解析
 * @note    TIM6 由 CubeMX 在 main 中 MX_TIM6_Init；此处仅启动中断并注册周期回调。
 */
#include "comm_task.h"
#include "main.h"
#include "phy.h"
#include "tim.h"
#include "transport.h"

#include "stm32g4xx_hal.h"

void Comm_Init(void)
{
  Transport_Init();
  Phy_Uart_Init();
  Phy_Rtt_Init();
  if (HAL_TIM_Base_Start_IT(&htim6) != HAL_OK) {
    Error_Handler();
  }
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6) {
    CommTask_OnTick();
  }
}

void CommTask_OnTick(void)
{
  uint8_t b;
  while (Phy_Uart_RxPop(&b) != 0) {
    Transport_RxFeedByte(b);
  }
  uint8_t rbuf[32];
  for (;;) {
    unsigned n = Phy_Rtt_ReadDown(rbuf, (unsigned)sizeof(rbuf));
    if (n == 0U) {
      break;
    }
    for (unsigned i = 0U; i < n; i++) {
      Transport_RxFeedByte(rbuf[i]);
    }
  }
}
