/*********************************************************************
* @file    rtt_printf.h
* @brief   SEGGER RTT 功能扩展头文件
*          提供支持浮点数打印的 rtt_printf 函数
* @note    此文件是对 SEGGER RTT 的扩展，提供完整的 printf 功能
*          包括浮点数格式化输出
**********************************************************************
* @attention
*
* Copyright (c) 2025
* All rights reserved.
*
* 本文件扩展了 SEGGER RTT 的功能，添加了支持浮点数打印的 rtt_printf 函数
*
**********************************************************************
*/

#ifndef RTT_PRINTF_H
#define RTT_PRINTF_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "SEGGER_RTT.h"
#include <stdarg.h>
#include <stdio.h>

/* Exported defines ----------------------------------------------------------*/
/**
 * @brief RTT printf 缓冲区大小
 * @note 可根据应用需求调整：
 *       - 128: 简单调试信息
 *       - 256: 一般应用（推荐）
 *       - 512: 复杂格式化输出
 *       - 1024: 大量数据输出
 */
#ifndef RTT_PRINTF_BUFFER_SIZE
  #define RTT_PRINTF_BUFFER_SIZE 256
#endif

/* Exported functions --------------------------------------------------------*/

/**
 * @brief  RTT格式化打印函数（支持浮点数）
 * @param  fmt 格式化字符串，支持标准printf格式
 * @param  ... 可变参数列表
 * @return 写入的字符数，如果出错返回负数
 * @note   使用标准库的vsnprintf实现完整的printf功能，包括：
 *         - 整数: %d, %u, %x, %o
 *         - 浮点数: %f, %e, %g, %.2f 等
 *         - 字符和字符串: %c, %s
 *         - 指针: %p
 * @example
 *   rtt_printf("计数: %d\r\n", counter);
 *   rtt_printf("角度: %.4f rad\r\n", angle);
 *   rtt_printf("电压: %.2f V, 电流: %.3f A\r\n", voltage, current);
 */
int rtt_printf(const char *fmt, ...);

#ifdef __cplusplus
}
#endif

#endif /* RTT_PRINTF_H */

