/*********************************************************************
* @file    rtt_printf.c
* @brief   SEGGER RTT 功能扩展实现
*          提供支持浮点数打印的 rtt_printf 函数实现
**********************************************************************
* @attention
*
* Copyright (c) 2025
* All rights reserved.
*
**********************************************************************
*/

/* Includes ------------------------------------------------------------------*/
#include "rtt_printf.h"

/* Private defines ----------------------------------------------------------*/

/* Private variables --------------------------------------------------------*/

/* Private function prototypes -----------------------------------------------*/

/* Exported functions --------------------------------------------------------*/

/**
 * @brief  RTT格式化打印函数（支持浮点数）
 * @param  fmt 格式化字符串
 * @param  ... 可变参数列表
 * @return 写入的字符数
 * @note   使用标准库的vsnprintf实现完整的printf功能，包括浮点数打印
 */
int rtt_printf(const char *fmt, ...) 
{
  int     n;
  char    aBuffer[RTT_PRINTF_BUFFER_SIZE];
  va_list args;

  va_start(args, fmt);
  n = vsnprintf(aBuffer, sizeof(aBuffer), fmt, args);
  if (n > (int)sizeof(aBuffer)) {
    // 如果格式化后的字符串超过缓冲区大小，只输出缓冲区大小的内容
    SEGGER_RTT_Write(0, aBuffer, sizeof(aBuffer));
  } else if (n > 0) {
    // 正常情况，输出格式化后的字符串
    SEGGER_RTT_Write(0, aBuffer, n);
  }
  va_end(args);
  return n;
}

