/**
 * @file    boot_layout.h
 * @brief   Bootloader 与应用程序 Flash 分区（须与链接脚本一致）
 */
#ifndef BOOT_LAYOUT_H
#define BOOT_LAYOUT_H

#include <stdint.h>

/** @brief Bootloader 区大小（字节），32KB */
#define BOOTLOADER_SIZE (32U * 1024U)

/** @brief 应用程序区起始地址（向量表） */
#define APP_START_ADDRESS (0x08000000UL + (uint32_t)BOOTLOADER_SIZE)

/** @brief 应用程序区可用 Flash（字节），96KB */
#define APP_FLASH_SIZE (128U * 1024U - BOOTLOADER_SIZE)

#endif /* BOOT_LAYOUT_H */
