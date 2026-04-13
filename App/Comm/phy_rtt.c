/**
 * @file    phy_rtt.c
 * @brief   RTT：独立通道，避免占用通道 0 的 printf
 */
#include "phy_rtt.h"
#include "comm_config.h"

#include "SEGGER_RTT.h"

void Phy_Rtt_Init(void)
{
  (void)SEGGER_RTT_Init();
}

unsigned Phy_Rtt_ReadDown(uint8_t *buf, unsigned max_len)
{
  if (buf == NULL || max_len == 0U) {
    return 0U;
  }
  return (unsigned)SEGGER_RTT_Read((int)COMM_RTT_CHANNEL, buf, (unsigned int)max_len);
}

void Phy_Rtt_TxWrite(const uint8_t *data, uint16_t len)
{
  if (data == NULL || len == 0U) {
    return;
  }
  (void)SEGGER_RTT_Write((int)COMM_RTT_CHANNEL, data, (unsigned int)len);
}
