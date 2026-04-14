/**
 * @file    comm_task.c
 * @brief   聚合 UART/RTT 字节流并驱动传输层解析
 * @note    TIM6 由 CubeMX 在 main 中 MX_TIM6_Init；此处仅启动中断并注册周期回调。
 */
#include "comm_task.h"
#include "boot_iap_request.h"
#include "comm_config.h"
#include "main.h"
#include "phy.h"
#include "tim.h"
#include "transport.h"

#include "stm32g4xx_hal.h"

static volatile uint32_t s_tick_count;
static volatile uint32_t s_uart_bytes_total;
static volatile uint32_t s_rtt_bytes_total;
static volatile uint32_t s_max_bytes_per_tick;
static volatile uint32_t s_max_tick_us;

static uint32_t perf_cycles_now(void)
{
  if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0U) {
    return 0U;
  }
  return DWT->CYCCNT;
}

static uint32_t perf_cycles_to_us(uint32_t cyc)
{
  if (SystemCoreClock == 0U) {
    return 0U;
  }
  uint64_t us = ((uint64_t)cyc * 1000000ULL) / (uint64_t)SystemCoreClock;
  return (uint32_t)us;
}

void Comm_Init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0U;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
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
  uint32_t t0 = perf_cycles_now();
  uint32_t uart_n = 0U;
  uint32_t rtt_n = 0U;
  uint8_t b;
  while (uart_n < COMM_TICK_UART_BUDGET && (Phy_Uart_RxPop(&b) != 0)) {
    Transport_RxFeedByte(b);
    uart_n++;
  }
  uint8_t rbuf[32];
  while (rtt_n < COMM_TICK_RTT_BUDGET) {
    unsigned n = Phy_Rtt_ReadDown(rbuf, (unsigned)sizeof(rbuf));
    if (n == 0U) {
      break;
    }
    if (rtt_n + n > COMM_TICK_RTT_BUDGET) {
      n = (unsigned)(COMM_TICK_RTT_BUDGET - rtt_n);
    }
    for (unsigned i = 0U; i < n; i++) {
      Transport_RxFeedByte(rbuf[i]);
    }
    rtt_n += n;
  }
  BootIapRequest_PollExecute();
  s_tick_count++;
  s_uart_bytes_total += uart_n;
  s_rtt_bytes_total += rtt_n;
  uint32_t sum = uart_n + rtt_n;
  if (sum > s_max_bytes_per_tick) {
    s_max_bytes_per_tick = sum;
  }
  uint32_t t1 = perf_cycles_now();
  if (t1 >= t0) {
    uint32_t us = perf_cycles_to_us(t1 - t0);
    if (us > s_max_tick_us) {
      s_max_tick_us = us;
    }
  }
}

uint32_t CommTask_GetTickCount(void)
{
  return s_tick_count;
}

uint32_t CommTask_GetUartBytesTotal(void)
{
  return s_uart_bytes_total;
}

uint32_t CommTask_GetRttBytesTotal(void)
{
  return s_rtt_bytes_total;
}

uint32_t CommTask_GetMaxBytesPerTick(void)
{
  return s_max_bytes_per_tick;
}

uint32_t CommTask_GetMaxTickTimeUs(void)
{
  return s_max_tick_us;
}
