/**
 * @file    boot_iap_request.h
 * @brief   应用请求进入 Bootloader IAP：TAMP 备份寄存器魔数 + 软复位（与 Bootloader 共用）
 */
#ifndef BOOT_IAP_REQUEST_H
#define BOOT_IAP_REQUEST_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 写入 REG_SYS_BOOTLOADER_REQ 时必须携带的密钥（32bit），误写概率低。
 */
#define BOOT_IAP_REG_ARM_KEY 0x5A5A10ADu

/**
 * @brief 由协议层在写寄存器匹配密钥后调用：置位内部标志，待应答帧发出后再复位。
 */
void BootIapRequest_ArmForResetAfterAck(void);

/**
 * @brief 通信任务周期末尾调用：若已请求，则等待 UART 发空后写备份魔数并 NVIC 复位。
 */
void BootIapRequest_PollExecute(void);

/**
 * @brief Bootloader 上电早期调用：若备份寄存器为请求魔数则清除并返回非 0，并在一段时间内禁止静默跳转应用。
 * @retval 0 无请求
 * @retval 非0 已消费一次「进 IAP」请求
 */
uint8_t BootIapRequest_ConsumeIfPending(void);

/**
 * @brief Bootloader：为 true 时不应因 UART 静默而跳应用（超时或释放后恢复）。
 */
uint8_t BootIapRequest_SilenceJumpSuppressed(void);

/**
 * @brief Bootloader：IAP 中止/失败等路径调用，允许恢复静默超时跳转应用。
 */
void BootIapRequest_ReleaseSilenceJumpSuppress(void);

#ifdef __cplusplus
}
#endif

#endif /* BOOT_IAP_REQUEST_H */
