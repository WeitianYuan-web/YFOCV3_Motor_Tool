/**
 * @file    protocol.h
 * @brief   协议层：命令码、应答、固件分片状态机（Flash 写入为占位）
 */
#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 请求方命令码（应答 = cmd|0x80 成功，cmd|0xC0 失败 + 1 字节错误码） */
#define CMD_PING 0x01U
#define CMD_GET_STATUS 0x02U
#define CMD_JOINT_CMD 0x10U
#define CMD_FW_START 0x20U
#define CMD_FW_DATA 0x21U
#define CMD_FW_COMMIT 0x22U
#define CMD_FW_ABORT 0x23U

/** @brief 寄存器读：载荷 addr(u16 LE)+count(u8)，应答 addr+count 个 u32(LE) */
#define CMD_REG_READ 0x30U
/** @brief 寄存器写：载荷 addr(u16)+count(u8)+数据 */
#define CMD_REG_WRITE 0x31U
/** @brief 清除锁存故障：载荷 mask(u32 LE)，应答 latched(u32 LE) */
#define CMD_FAULT_CLEAR 0x32U

#define CMD_RSP_OK_MASK 0x80U
#define CMD_RSP_ERR_MASK 0xC0U

void Protocol_HandleFrame(uint8_t cmd, const uint8_t *payload, uint16_t len);

/**
 * @brief Bootloader 下：是否处于 IAP 会话（FW_START 已接受且未结束）；主程序固定为 0。
 */
uint8_t Protocol_IsBootloaderIapSessionActive(void);
uint32_t Protocol_GetMaxFrameHandleUs(void);

#ifdef __cplusplus
}
#endif

#endif /* PROTOCOL_H */
