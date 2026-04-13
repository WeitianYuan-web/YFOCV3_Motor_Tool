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
 * @brief  从 RTT Down 缓冲读取若干字节到 buf
 * @retval 实际读取字节数
 */
unsigned Phy_Rtt_ReadDown(uint8_t *buf, unsigned max_len);

/**
 * @brief  向 RTT Up 写入（调试用，可与 UART 镜像）
 */
void Phy_Rtt_TxWrite(const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* PHY_H */
