/**
 * @file    boot_jump.c
 * @brief   应用程序区校验与跳转（VTOR 置于 APP_START_ADDRESS）
 */
#include "boot_jump.h"
#include "boot_layout.h"
#include "stm32g4xx_hal.h"

int Boot_AppImageLooksValid(void)
{
  uint32_t sp = *(volatile uint32_t *)APP_START_ADDRESS;
  uint32_t rv = *(volatile uint32_t *)(APP_START_ADDRESS + 4U);
  if ((sp & 0xFFF00000UL) != 0x20000000UL) {
    return 0;
  }
  if (rv == 0xFFFFFFFFUL || rv == 0U) {
    return 0;
  }
  return 1;
}

void Boot_JumpToApplication(void)
{
  uint32_t sp = *(volatile uint32_t *)APP_START_ADDRESS;
  uint32_t rv = *(volatile uint32_t *)(APP_START_ADDRESS + 4U);
  typedef void (*app_fn_t)(void);
  uint32_t app = rv | 1U;

  __disable_irq();
  (void)HAL_RCC_DeInit();
  (void)HAL_DeInit();
  SysTick->CTRL = 0U;
  SysTick->LOAD = 0U;
  SysTick->VAL = 0U;
  for (uint32_t i = 0U; i < 8U; i++) {
    NVIC->ICER[i] = 0xFFFFFFFFUL;
    NVIC->ICPR[i] = 0xFFFFFFFFUL;
  }
  __set_MSP(sp);
  SCB->VTOR = APP_START_ADDRESS;
  ((app_fn_t)app)();
}
