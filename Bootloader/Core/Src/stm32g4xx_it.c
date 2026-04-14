/**
 * @file    stm32g4xx_it.c
 * @brief   Bootloader 中断服务（USART2）
 */
#include "main.h"
#include "stm32g4xx_it.h"
#include "usart.h"
#include "phy.h"

void NMI_Handler(void)
{
  while (1) {
  }
}

void HardFault_Handler(void)
{
  while (1) {
  }
}

void MemManage_Handler(void)
{
  while (1) {
  }
}

void BusFault_Handler(void)
{
  while (1) {
  }
}

void UsageFault_Handler(void)
{
  while (1) {
  }
}

void SVC_Handler(void)
{
}

void DebugMon_Handler(void)
{
}

void PendSV_Handler(void)
{
}

void SysTick_Handler(void)
{
  HAL_IncTick();
}

/**
 * @brief USART2 RX DMA 中断（在 Bootloader 中同样使用 DMA TX）。
 */
void DMA1_Channel1_IRQHandler(void)
{
  HAL_DMA_IRQHandler(&hdma_usart2_rx);
}

/**
 * @brief USART2 TX DMA 中断：TC 完成后调用 HAL_UART_TxCpltCallback → 清除 gState → uart_tx_kick。
 * @note  缺少此 handler 时 DMA TX 完成后跑入 Default_Handler（无限循环），导致 Bootloader 锁死。
 */
void DMA1_Channel2_IRQHandler(void)
{
  HAL_DMA_IRQHandler(&hdma_usart2_tx);
}

/**
 * @brief USART2 全局中断（与主程序逻辑相同：先 while 排空 RXNE，再 HAL 处理 TC）。
 */
void USART2_IRQHandler(void)
{
  uint32_t isr = READ_REG(huart2.Instance->ISR);

  while ((isr & USART_ISR_RXNE_RXFNE) != 0U) {
    uint8_t b = (uint8_t)(READ_REG(huart2.Instance->RDR) & 0xFFU);
    Phy_Uart_RxIsrByte(b);
    isr = READ_REG(huart2.Instance->ISR);
  }

  if ((isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE)) != 0U) {
    if ((isr & USART_ISR_ORE) != 0U) {
      Phy_Uart_RxIsrOre();
    }
    WRITE_REG(huart2.Instance->ICR,
              USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF);
  }

  HAL_UART_IRQHandler(&huart2);
}
