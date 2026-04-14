/**
 * @file    comm_task.h
 * @brief   2kHz 通讯任务入口与初始化
 */
#ifndef COMM_TASK_H
#define COMM_TASK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void Comm_Init(void);

/**
 * @brief  由 TIM6 中断或 HAL_TIM_PeriodElapsedCallback 调用（500µs 周期）
 */
void CommTask_OnTick(void);

uint32_t CommTask_GetTickCount(void);
uint32_t CommTask_GetUartBytesTotal(void);
uint32_t CommTask_GetRttBytesTotal(void);
uint32_t CommTask_GetMaxBytesPerTick(void);
uint32_t CommTask_GetMaxTickTimeUs(void);

#ifdef __cplusplus
}
#endif

#endif /* COMM_TASK_H */
