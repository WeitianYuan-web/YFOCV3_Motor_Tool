/**
 * @file    phy.h
 * @brief   物理层对外接口（UART / RTT）
 */
#ifndef PHY_H
#define PHY_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void Phy_Uart_Init(void);
void Phy_Rtt_Init(void);

/**
 * @brief  从 UART RX 环形缓冲取一字节
 * @param  out 输出字节
 * @retval 1 有数据，0 空
 */
int Phy_Uart_RxPop(uint8_t *out);

/**
 * @brief  将多字节写入 UART 发送队列（非阻塞）
 * @retval 0 成功，-1 队列满
 */
int Phy_Uart_TxPush(const uint8_t *data, uint16_t len);

/**
 * @brief  阻塞直到 UART TX 环形缓冲与 DMA 发送全部完成（用于复位前刷完应答帧）
 */
void Phy_Uart_TxWaitIdle(void);

/**
 * @brief  从 RTT Down 缓冲读取若干字节到 buf
 * @retval 实际读取字节数
 */
unsigned Phy_Rtt_ReadDown(uint8_t *buf, unsigned max_len);

/**
 * @brief  向 RTT Up 写入（调试用，可与 UART 镜像）
 */
void Phy_Rtt_TxWrite(const uint8_t *data, uint16_t len);

uint32_t Phy_Uart_GetRxOverflowCount(void);
uint32_t Phy_Uart_GetTxDropCount(void);
uint32_t Phy_Uart_GetRxOreCount(void);

/**
 * @brief 在 USART2_IRQHandler 中读取 RDR 后直接调用，将字节压入 RX 环。
 * @note  仅在 ISR 上下文调用，无需互斥保护。
 */
void Phy_Uart_RxIsrByte(uint8_t b);

/**
 * @brief 在 USART2_IRQHandler 检测到 ORE 后调用，计数过载事件。
 */
void Phy_Uart_RxIsrOre(void);

/**
 * @brief 返回 RXNE ISR 累计触发字节数（含溢出），用于诊断 ISR 是否实际触发。
 */
uint32_t Phy_Uart_GetRxIsrTotal(void);

#ifdef __cplusplus
}
#endif

#endif /* PHY_H */
