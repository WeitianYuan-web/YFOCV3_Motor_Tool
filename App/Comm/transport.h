/**
 * @file    transport.h
 * @brief   传输层：帧定界、长度、CRC16（CCITT-FALSE）
 */
#ifndef TRANSPORT_H
#define TRANSPORT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void Transport_Init(void);

/**
 * @brief  逐字节喂入接收解析器（来自 UART 与 RTT）
 */
void Transport_RxFeedByte(uint8_t b);

uint32_t Transport_GetRxErrorCount(void);

/**
 * @brief  发送一帧（自动组 SOF/VER/CRC）
 * @retval 0 成功，-1 失败（UART 队列满等）
 */
int Transport_SendFrame(uint8_t cmd, const uint8_t *payload, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* TRANSPORT_H */
