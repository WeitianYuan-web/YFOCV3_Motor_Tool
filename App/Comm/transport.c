/**
 * @file    transport.c
 * @brief   帧格式：0xA5 0x5A | VER | CMD | LEN(LE) | PAYLOAD | CRC16(LE)
 *          CRC16 覆盖 VER+CMD+LEN(2)+PAYLOAD（CCITT-FALSE, poly 0x1021）
 */
#include "transport.h"
#include "comm_config.h"
#include "phy.h"
#include "protocol.h"

#include <string.h>

#define TR_SOF0 0xA5U
#define TR_SOF1 0x5AU

typedef enum {
  TR_WAIT_SOF0 = 0,
  TR_WAIT_SOF1,
  TR_VER,
  TR_CMD,
  TR_LEN_LO,
  TR_LEN_HI,
  TR_PAYLOAD,
  TR_CRC_LO,
  TR_CRC_HI,
} tr_state_t;

static tr_state_t s_st;
static uint8_t s_ver;
static uint8_t s_cmd;
static uint16_t s_len;
static uint16_t s_pay_idx;
static uint8_t s_payload[COMM_MAX_PAYLOAD];
static uint8_t s_crc_lo_byte;
static uint32_t s_rx_err;
static uint16_t s_rx_crc;
static uint16_t s_crc16_tab[256];
static uint8_t s_crc16_tab_inited;

static void crc16_table_init_once(void)
{
  if (s_crc16_tab_inited != 0U) {
    return;
  }
  for (uint32_t i = 0U; i < 256U; i++) {
    uint16_t c = (uint16_t)(i << 8U);
    for (uint32_t j = 0U; j < 8U; j++) {
      if ((c & 0x8000U) != 0U) {
        c = (uint16_t)((c << 1U) ^ 0x1021U);
      } else {
        c = (uint16_t)(c << 1U);
      }
    }
    s_crc16_tab[i] = c;
  }
  s_crc16_tab_inited = 1U;
}

static uint16_t crc16_ccitt_block(const uint8_t *data, uint32_t n)
{
  crc16_table_init_once();
  uint16_t crc = 0xFFFFU;
  for (uint32_t i = 0U; i < n; i++) {
    uint8_t idx = (uint8_t)((crc >> 8U) ^ data[i]);
    crc = (uint16_t)((crc << 8U) ^ s_crc16_tab[idx]);
  }
  return crc;
}

static uint16_t crc16_ccitt_byte(uint16_t crc, uint8_t b)
{
  crc16_table_init_once();
  uint8_t idx = (uint8_t)((crc >> 8U) ^ b);
  return (uint16_t)((crc << 8U) ^ s_crc16_tab[idx]);
}

static void parse_reset(void)
{
  s_st = TR_WAIT_SOF0;
}

void Transport_Init(void)
{
  parse_reset();
  s_rx_err = 0U;
}

uint32_t Transport_GetRxErrorCount(void)
{
  return s_rx_err;
}

void Transport_RxFeedByte(uint8_t b)
{
  switch (s_st) {
    case TR_WAIT_SOF0:
      if (b == TR_SOF0) {
        s_st = TR_WAIT_SOF1;
      }
      break;
    case TR_WAIT_SOF1:
      if (b == TR_SOF1) {
        s_st = TR_VER;
      } else if (b == TR_SOF0) {
        s_st = TR_WAIT_SOF1;
      } else {
        s_st = TR_WAIT_SOF0;
      }
      break;
    case TR_VER:
      s_ver = b;
      if (s_ver != COMM_PROTO_VER) {
        s_rx_err++;
        parse_reset();
        break;
      }
      s_rx_crc = 0xFFFFU;
      s_rx_crc = crc16_ccitt_byte(s_rx_crc, b);
      s_st = TR_CMD;
      break;
    case TR_CMD:
      s_cmd = b;
      s_rx_crc = crc16_ccitt_byte(s_rx_crc, b);
      s_st = TR_LEN_LO;
      break;
    case TR_LEN_LO:
      s_len = b;
      s_rx_crc = crc16_ccitt_byte(s_rx_crc, b);
      s_st = TR_LEN_HI;
      break;
    case TR_LEN_HI:
      s_len |= (uint16_t)b << 8U;
      s_rx_crc = crc16_ccitt_byte(s_rx_crc, b);
      if (s_len > COMM_MAX_PAYLOAD) {
        s_rx_err++;
        parse_reset();
        break;
      }
      s_pay_idx = 0U;
      if (s_len == 0U) {
        s_st = TR_CRC_LO;
      } else {
        s_st = TR_PAYLOAD;
      }
      break;
    case TR_PAYLOAD:
      s_payload[s_pay_idx++] = b;
      s_rx_crc = crc16_ccitt_byte(s_rx_crc, b);
      if (s_pay_idx >= s_len) {
        s_st = TR_CRC_LO;
      }
      break;
    case TR_CRC_LO:
      s_crc_lo_byte = b;
      s_st = TR_CRC_HI;
      break;
    case TR_CRC_HI: {
      uint16_t got = (uint16_t)s_crc_lo_byte | ((uint16_t)b << 8U);
      uint16_t expect = s_rx_crc;
      if (got != expect) {
        s_rx_err++;
        parse_reset();
        break;
      }
      Protocol_HandleFrame(s_cmd, s_payload, s_len);
      parse_reset();
      break;
    }
    default:
      parse_reset();
      break;
  }
}

static int transport_build_and_send(uint8_t cmd, const uint8_t *payload, uint16_t len)
{
  uint8_t buf[8U + COMM_MAX_PAYLOAD];
  uint16_t crc;
  if (len > COMM_MAX_PAYLOAD) {
    return -1;
  }
  uint32_t ix = 0U;
  buf[ix++] = TR_SOF0;
  buf[ix++] = TR_SOF1;
  buf[ix++] = COMM_PROTO_VER;
  buf[ix++] = cmd;
  buf[ix++] = (uint8_t)(len & 0xFFU);
  buf[ix++] = (uint8_t)((len >> 8U) & 0xFFU);
  if (len > 0U) {
    (void)memcpy(&buf[ix], payload, len);
    ix += len;
  }
  crc = crc16_ccitt_block(&buf[2], (uint32_t)(4U + len));
  buf[ix++] = (uint8_t)(crc & 0xFFU);
  buf[ix++] = (uint8_t)((crc >> 8U) & 0xFFU);
  if (Phy_Uart_TxPush(buf, (uint16_t)ix) != 0) {
    return -1;
  }
#if COMM_MIRROR_TO_RTT
  Phy_Rtt_TxWrite(buf, (uint16_t)ix);
#endif
  return 0;
}

int Transport_SendFrame(uint8_t cmd, const uint8_t *payload, uint16_t len)
{
  return transport_build_and_send(cmd, payload, len);
}
