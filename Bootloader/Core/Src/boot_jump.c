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

/**
 * @brief 真正执行跳转的内联汇编桩——必须为 noreturn 且不依赖栈。
 *
 * @details 问题根因（-Os 尾调用优化导致 HardFault）：
 *          编译器对 `((app_fn_t)app)()` 应用 TCO，将函数 epilogue（pop {regs}）
 *          移至 BX 之前；但此时 MSP 已被 __set_MSP(sp) 改为 App 初始栈顶
 *          (= _estack = RAM 顶 = 0x20008000)，从该地址 pop 越界导致 HardFault。
 *
 *          解法：用内联汇编同步完成 "msr msp; bx" 两步，完全绕过编译器
 *          生成的 prologue/epilogue，不依赖任何基于 SP 的寄存器保存/恢复。
 */
__attribute__((noreturn))
static void boot_do_jump(uint32_t sp, uint32_t entry)
{
  __asm volatile (
    "msr msp, %[sp]    \n"  /* 设置 MSP 为 App 初始栈指针 */
    "bx  %[entry]      \n"  /* 跳转到 App Reset_Handler（不保存 LR）*/
    :
    : [sp] "r" (sp), [entry] "r" (entry)
    : "memory"
  );
  /* __attribute__((noreturn)) + __builtin_unreachable 告知编译器此路永不返回 */
  __builtin_unreachable();
}

void Boot_JumpToApplication(void)
{
  uint32_t sp    = *(volatile uint32_t *)APP_START_ADDRESS;
  uint32_t entry = (*(volatile uint32_t *)(APP_START_ADDRESS + 4U)) | 1U; /* Thumb bit */

  __disable_irq();
  (void)HAL_RCC_DeInit();
  (void)HAL_DeInit();
  SysTick->CTRL = 0U;
  SysTick->LOAD = 0U;
  SysTick->VAL  = 0U;
  for (uint32_t i = 0U; i < 8U; i++) {
    NVIC->ICER[i] = 0xFFFFFFFFUL;
    NVIC->ICPR[i] = 0xFFFFFFFFUL;
  }
  SCB->VTOR = APP_START_ADDRESS;
  boot_do_jump(sp, entry); /* 永不返回 */
}
