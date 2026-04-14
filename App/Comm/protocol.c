/**
 * @file    protocol.c
 * @brief   协议处理：心跳、状态、关节占位、固件分片（主程序仅 CRC；Bootloader 写 Flash）
 */
#include "protocol.h"
#include "comm_config.h"
#include "protocol_reg.h"
#include "transport.h"

#include "stm32g4xx_hal.h"

#ifdef BOOTLOADER_BUILD
#include "boot_iap_request.h"
#include "boot_layout.h"
#include "stm32g4xx_hal_flash.h"
#include "stm32g4xx_hal_flash_ex.h"
#include <string.h>
#endif

#define ERR_BAD_LEN 0x01U
#define ERR_SEQ 0x02U
#define ERR_CRC 0x03U
#define ERR_STATE 0x04U
#define ERR_FLASH 0x05U
#define ERR_ACCESS 0x10U
#define ERR_MODE 0x11U
#define ERR_RANGE 0x12U
#define ERR_FAULT_ACTIVE 0x14U

#ifdef BOOTLOADER_BUILD
typedef struct {
  uint8_t buf[8];
  uint32_t n;
  uint32_t addr;
} bl_wr_t;

static bl_wr_t s_bl_wr;
static volatile uint8_t s_bl_iap_session;
static uint8_t s_bl_flash_open;

static HAL_StatusTypeDef bl_flash_open(void)
{
  if (s_bl_flash_open != 0U) {
    return HAL_OK;
  }
  if (HAL_FLASH_Unlock() != HAL_OK) {
    return HAL_ERROR;
  }
  s_bl_flash_open = 1U;
  return HAL_OK;
}

static HAL_StatusTypeDef bl_flash_close(void)
{
  if (s_bl_flash_open == 0U) {
    return HAL_OK;
  }
  if (HAL_FLASH_Lock() != HAL_OK) {
    return HAL_ERROR;
  }
  s_bl_flash_open = 0U;
  return HAL_OK;
}

static void bl_wr_reset(void)
{
  s_bl_wr.n = 0U;
  s_bl_wr.addr = APP_START_ADDRESS;
}

static HAL_StatusTypeDef bl_wr_push(const uint8_t *data, uint32_t len)
{
  for (uint32_t i = 0U; i < len; i++) {
    s_bl_wr.buf[s_bl_wr.n++] = data[i];
    if (s_bl_wr.n == 8U) {
      uint64_t dw;
      (void)memcpy(&dw, s_bl_wr.buf, sizeof(dw));
      if (bl_flash_open() != HAL_OK) {
        return HAL_ERROR;
      }
      HAL_StatusTypeDef st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, s_bl_wr.addr, dw);
      if (st != HAL_OK) {
        return st;
      }
      s_bl_wr.addr += 8U;
      s_bl_wr.n = 0U;
    }
  }
  return HAL_OK;
}

static HAL_StatusTypeDef bl_wr_flush_ff(void)
{
  if (s_bl_wr.n == 0U) {
    return HAL_OK;
  }
  while (s_bl_wr.n < 8U) {
    s_bl_wr.buf[s_bl_wr.n++] = 0xFFU;
  }
  uint64_t dw;
  (void)memcpy(&dw, s_bl_wr.buf, sizeof(dw));
  if (bl_flash_open() != HAL_OK) {
    return HAL_ERROR;
  }
  HAL_StatusTypeDef st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, s_bl_wr.addr, dw);
  if (st != HAL_OK) {
    return st;
  }
  s_bl_wr.addr += 8U;
  s_bl_wr.n = 0U;
  return HAL_OK;
}

static HAL_StatusTypeDef bl_erase_app(void)
{
  FLASH_EraseInitTypeDef erase_init;
  uint32_t page_error = 0U;
  erase_init.TypeErase = FLASH_TYPEERASE_PAGES;
  erase_init.Banks = FLASH_BANK_1;
  erase_init.Page = (uint32_t)((APP_START_ADDRESS - FLASH_BASE) / FLASH_PAGE_SIZE);
  erase_init.NbPages = (uint32_t)(APP_FLASH_SIZE / FLASH_PAGE_SIZE);
  if (bl_flash_open() != HAL_OK) {
    return HAL_ERROR;
  }
  HAL_StatusTypeDef st = HAL_FLASHEx_Erase(&erase_init, &page_error);
  return st;
}
#endif /* BOOTLOADER_BUILD */

typedef enum {
  FW_ST_IDLE = 0,
  FW_ST_RECEIVING = 1,
} fw_state_t;

static fw_state_t s_fw_st;
static uint32_t s_fw_total;
static uint32_t s_fw_image_crc;
static uint32_t s_fw_received;
static uint16_t s_fw_expect_seq;
static uint32_t s_fw_crc; /* 流式 CRC32（IEEE，与上位机一致） */
static uint32_t s_fw_crc32_tab[256];
static uint8_t s_fw_crc32_tab_inited;
static volatile uint32_t s_perf_frame_handle_us_max;

static uint32_t perf_cycles_now(void)
{
  if ((DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) == 0U) {
    return 0U;
  }
  return DWT->CYCCNT;
}

static uint32_t perf_cycles_to_us(uint32_t cyc)
{
  if (SystemCoreClock == 0U) {
    return 0U;
  }
  uint64_t us = ((uint64_t)cyc * 1000000ULL) / (uint64_t)SystemCoreClock;
  return (uint32_t)us;
}

static void fw_crc32_table_init_once(void)
{
  if (s_fw_crc32_tab_inited != 0U) {
    return;
  }
  for (uint32_t i = 0U; i < 256U; i++) {
    uint32_t c = i;
    for (uint32_t j = 0U; j < 8U; j++) {
      c = (c >> 1U) ^ (0xEDB88320u & (uint32_t)-(int32_t)(c & 1u));
    }
    s_fw_crc32_tab[i] = c;
  }
  s_fw_crc32_tab_inited = 1U;
}

static void fw_crc_reset(void)
{
  s_fw_crc = 0xFFFFFFFFu;
}

static void fw_crc_feed(const uint8_t *p, uint32_t n)
{
  fw_crc32_table_init_once();
  for (uint32_t i = 0U; i < n; i++) {
    uint32_t idx = (s_fw_crc ^ (uint32_t)p[i]) & 0xFFU;
    s_fw_crc = (s_fw_crc >> 8U) ^ s_fw_crc32_tab[idx];
  }
}

static uint32_t fw_crc_final(void)
{
  return ~s_fw_crc;
}

static void reply_ok(uint8_t req, const uint8_t *pl, uint16_t len)
{
  uint8_t rsp = (uint8_t)(req | CMD_RSP_OK_MASK);
  (void)Transport_SendFrame(rsp, pl, len);
}

static void reply_err(uint8_t req, uint8_t err)
{
  uint8_t rsp = (uint8_t)(req | CMD_RSP_ERR_MASK);
  uint8_t pl[1] = { err };
  (void)Transport_SendFrame(rsp, pl, 1U);
}

static void handle_ping(const uint8_t *payload, uint16_t len)
{
  static const char pong[] = "PONG";
  if (len == 0U) {
    reply_ok(CMD_PING, (const uint8_t *)pong, (uint16_t)(sizeof(pong) - 1U));
  } else {
    reply_ok(CMD_PING, payload, len);
  }
}

static void handle_get_status(void)
{
  uint8_t buf[8];
  uint32_t ms = HAL_GetTick();
  uint16_t terr = (uint16_t)Transport_GetRxErrorCount();
  buf[0] = COMM_PROTO_VER;
  buf[1] = (uint8_t)(ms & 0xFFU);
  buf[2] = (uint8_t)((ms >> 8U) & 0xFFU);
  buf[3] = (uint8_t)((ms >> 16U) & 0xFFU);
  buf[4] = (uint8_t)((ms >> 24U) & 0xFFU);
  buf[5] = (uint8_t)s_fw_st;
  buf[6] = (uint8_t)(terr & 0xFFU);
  buf[7] = (uint8_t)((terr >> 8U) & 0xFFU);
  reply_ok(CMD_GET_STATUS, buf, sizeof(buf));
}

static void handle_joint_cmd(const uint8_t *payload, uint16_t len)
{
  /* 占位：原样环回（便于上位机验证链路） */
  reply_ok(CMD_JOINT_CMD, payload, len);
}

static void handle_fw_start(const uint8_t *payload, uint16_t len)
{
  if (len < 8U) {
    reply_err(CMD_FW_START, ERR_BAD_LEN);
    return;
  }
  uint32_t total = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8U) | ((uint32_t)payload[2] << 16U) |
                   ((uint32_t)payload[3] << 24U);
  uint32_t img_crc = (uint32_t)payload[4] | ((uint32_t)payload[5] << 8U) | ((uint32_t)payload[6] << 16U) |
                     ((uint32_t)payload[7] << 24U);
#ifdef BOOTLOADER_BUILD
  if (total == 0U || total > APP_FLASH_SIZE) {
    BootIapRequest_ReleaseSilenceJumpSuppress();
    (void)bl_flash_close();
    reply_err(CMD_FW_START, ERR_BAD_LEN);
    return;
  }
  if (bl_erase_app() != HAL_OK) {
    BootIapRequest_ReleaseSilenceJumpSuppress();
    (void)bl_flash_close();
    reply_err(CMD_FW_START, ERR_FLASH);
    return;
  }
  bl_wr_reset();
  s_bl_iap_session = 1U;
#endif
  s_fw_total = total;
  s_fw_image_crc = img_crc;
  s_fw_received = 0U;
  s_fw_expect_seq = 0U;
  s_fw_st = FW_ST_RECEIVING;
  fw_crc_reset();
  reply_ok(CMD_FW_START, NULL, 0U);
}

static void handle_fw_data(const uint8_t *payload, uint16_t len)
{
  if (s_fw_st != FW_ST_RECEIVING) {
    reply_err(CMD_FW_DATA, ERR_STATE);
    return;
  }
  if (len < 4U) {
    reply_err(CMD_FW_DATA, ERR_BAD_LEN);
    return;
  }
  uint16_t seq = (uint16_t)payload[0] | ((uint16_t)payload[1] << 8U);
  uint16_t chunk = (uint16_t)payload[2] | ((uint16_t)payload[3] << 8U);
  if (chunk > COMM_FW_CHUNK_MAX || len != (4U + chunk)) {
    reply_err(CMD_FW_DATA, ERR_BAD_LEN);
    return;
  }
  if (seq != s_fw_expect_seq) {
    reply_err(CMD_FW_DATA, ERR_SEQ);
    return;
  }
#ifdef BOOTLOADER_BUILD
  if (s_fw_received + chunk > s_fw_total) {
    reply_err(CMD_FW_DATA, ERR_BAD_LEN);
    return;
  }
  if (bl_wr_push(&payload[4], chunk) != HAL_OK) {
    BootIapRequest_ReleaseSilenceJumpSuppress();
    (void)bl_flash_close();
    reply_err(CMD_FW_DATA, ERR_FLASH);
    s_fw_st = FW_ST_IDLE;
    s_bl_iap_session = 0U;
    return;
  }
#endif
  s_fw_expect_seq++;
  fw_crc_feed(&payload[4], chunk);
  s_fw_received += chunk;
  uint8_t ack[4];
  ack[0] = (uint8_t)(s_fw_received & 0xFFU);
  ack[1] = (uint8_t)((s_fw_received >> 8U) & 0xFFU);
  ack[2] = (uint8_t)((s_fw_received >> 16U) & 0xFFU);
  ack[3] = (uint8_t)((s_fw_received >> 24U) & 0xFFU);
  reply_ok(CMD_FW_DATA, ack, sizeof(ack));
}

static void handle_fw_commit(void)
{
  if (s_fw_st != FW_ST_RECEIVING) {
    reply_err(CMD_FW_COMMIT, ERR_STATE);
    return;
  }
  uint32_t c = fw_crc_final();
  if (c != s_fw_image_crc) {
    reply_err(CMD_FW_COMMIT, ERR_CRC);
    s_fw_st = FW_ST_IDLE;
#ifdef BOOTLOADER_BUILD
    s_bl_iap_session = 0U;
    BootIapRequest_ReleaseSilenceJumpSuppress();
    (void)bl_flash_close();
#endif
    return;
  }
#ifdef BOOTLOADER_BUILD
  if (bl_wr_flush_ff() != HAL_OK) {
    BootIapRequest_ReleaseSilenceJumpSuppress();
    (void)bl_flash_close();
    reply_err(CMD_FW_COMMIT, ERR_FLASH);
    s_fw_st = FW_ST_IDLE;
    s_bl_iap_session = 0U;
    return;
  }
#endif
#ifndef BOOTLOADER_BUILD
  /* 主程序不写 Flash，仅 CRC 与声明一致 */
#endif
  {
    uint8_t pl[5];
    pl[0] = 0U; /* 0=校验通过 */
    pl[1] = (uint8_t)(c & 0xFFU);
    pl[2] = (uint8_t)((c >> 8U) & 0xFFU);
    pl[3] = (uint8_t)((c >> 16U) & 0xFFU);
    pl[4] = (uint8_t)((c >> 24U) & 0xFFU);
    reply_ok(CMD_FW_COMMIT, pl, sizeof(pl));
  }
  s_fw_st = FW_ST_IDLE;
#ifdef BOOTLOADER_BUILD
  s_bl_iap_session = 0U;
  (void)bl_flash_close();
  HAL_Delay(50);
  NVIC_SystemReset();
#endif
}

static void handle_fw_abort(void)
{
  s_fw_st = FW_ST_IDLE;
#ifdef BOOTLOADER_BUILD
  s_bl_iap_session = 0U;
  BootIapRequest_ReleaseSilenceJumpSuppress();
  (void)bl_flash_close();
#endif
  reply_ok(CMD_FW_ABORT, NULL, 0U);
}

#ifndef BOOTLOADER_BUILD
static uint8_t reg_err_to_proto(reg_err_t e)
{
  switch (e) {
    case REG_ERR_RANGE:
      return ERR_RANGE;
    case REG_ERR_ACCESS:
      return ERR_ACCESS;
    case REG_ERR_MODE:
      return ERR_MODE;
    case REG_ERR_FAULT_ACTIVE:
      return ERR_FAULT_ACTIVE;
    default:
      return ERR_BAD_LEN;
  }
}
#endif

static void handle_reg_read(const uint8_t *payload, uint16_t len)
{
#ifdef BOOTLOADER_BUILD
  (void)payload;
  (void)len;
  reply_err(CMD_REG_READ, ERR_STATE);
#else
  if (len < 3U) {
    reply_err(CMD_REG_READ, ERR_BAD_LEN);
    return;
  }
  uint16_t addr = (uint16_t)payload[0] | ((uint16_t)payload[1] << 8U);
  uint8_t count = payload[2];
  if (count == 0U) {
    reply_err(CMD_REG_READ, ERR_RANGE);
    return;
  }
  if (2U + (uint32_t)count * 4U > (uint32_t)COMM_MAX_PAYLOAD) {
    reply_err(CMD_REG_READ, ERR_RANGE);
    return;
  }
  uint8_t buf[COMM_MAX_PAYLOAD];
  buf[0] = (uint8_t)(addr & 0xFFU);
  buf[1] = (uint8_t)((addr >> 8U) & 0xFFU);
  reg_err_t e = Protocol_RegReadBlock(addr, count, buf + 2U);
  if (e != REG_OK) {
    reply_err(CMD_REG_READ, reg_err_to_proto(e));
    return;
  }
  reply_ok(CMD_REG_READ, buf, (uint16_t)(2U + (uint16_t)count * 4U));
#endif
}

static void handle_reg_write(const uint8_t *payload, uint16_t len)
{
#ifdef BOOTLOADER_BUILD
  (void)payload;
  (void)len;
  reply_err(CMD_REG_WRITE, ERR_STATE);
#else
  if (len < 3U) {
    reply_err(CMD_REG_WRITE, ERR_BAD_LEN);
    return;
  }
  uint16_t addr = (uint16_t)payload[0] | ((uint16_t)payload[1] << 8U);
  uint8_t count = payload[2];
  if (count == 0U) {
    reply_err(CMD_REG_WRITE, ERR_RANGE);
    return;
  }
  if (len != (3U + (uint16_t)count * 4U)) {
    reply_err(CMD_REG_WRITE, ERR_BAD_LEN);
    return;
  }
  reg_err_t e = Protocol_RegWriteBlock(addr, count, payload + 3U);
  if (e != REG_OK) {
    reply_err(CMD_REG_WRITE, reg_err_to_proto(e));
    return;
  }
  reply_ok(CMD_REG_WRITE, NULL, 0U);
#endif
}

static void handle_fault_clear(const uint8_t *payload, uint16_t len)
{
#ifdef BOOTLOADER_BUILD
  (void)payload;
  (void)len;
  reply_err(CMD_FAULT_CLEAR, ERR_STATE);
#else
  if (len < 4U) {
    reply_err(CMD_FAULT_CLEAR, ERR_BAD_LEN);
    return;
  }
  uint32_t mask = (uint32_t)payload[0] | ((uint32_t)payload[1] << 8U) | ((uint32_t)payload[2] << 16U) |
                  ((uint32_t)payload[3] << 24U);
  uint32_t latched = 0U;
  reg_err_t e = Protocol_RegFaultClear(mask, &latched);
  if (e != REG_OK) {
    reply_err(CMD_FAULT_CLEAR, reg_err_to_proto(e));
    return;
  }
  {
    uint8_t pl[4];
    pl[0] = (uint8_t)(latched & 0xFFU);
    pl[1] = (uint8_t)((latched >> 8U) & 0xFFU);
    pl[2] = (uint8_t)((latched >> 16U) & 0xFFU);
    pl[3] = (uint8_t)((latched >> 24U) & 0xFFU);
    reply_ok(CMD_FAULT_CLEAR, pl, sizeof(pl));
  }
#endif
}

void Protocol_HandleFrame(uint8_t cmd, const uint8_t *payload, uint16_t len)
{
  uint32_t t0 = perf_cycles_now();
  if ((cmd & CMD_RSP_OK_MASK) != 0U) {
    /* 忽略对端应答帧 */
    return;
  }

  switch (cmd) {
    case CMD_PING:
      handle_ping(payload, len);
      break;
    case CMD_GET_STATUS:
      if (len != 0U) {
        reply_err(CMD_GET_STATUS, ERR_BAD_LEN);
      } else {
        handle_get_status();
      }
      break;
    case CMD_JOINT_CMD:
      handle_joint_cmd(payload, len);
      break;
    case CMD_FW_START:
      handle_fw_start(payload, len);
      break;
    case CMD_FW_DATA:
      handle_fw_data(payload, len);
      break;
    case CMD_FW_COMMIT:
      if (len != 0U) {
        reply_err(CMD_FW_COMMIT, ERR_BAD_LEN);
      } else {
        handle_fw_commit();
      }
      break;
    case CMD_FW_ABORT:
      handle_fw_abort();
      break;
    case CMD_REG_READ:
      handle_reg_read(payload, len);
      break;
    case CMD_REG_WRITE:
      handle_reg_write(payload, len);
      break;
    case CMD_FAULT_CLEAR:
      handle_fault_clear(payload, len);
      break;
    default:
      break;
  }
  uint32_t t1 = perf_cycles_now();
  if (t1 >= t0) {
    uint32_t us = perf_cycles_to_us(t1 - t0);
    if (us > s_perf_frame_handle_us_max) {
      s_perf_frame_handle_us_max = us;
    }
  }
}

uint8_t Protocol_IsBootloaderIapSessionActive(void)
{
#ifdef BOOTLOADER_BUILD
  return s_bl_iap_session;
#else
  return 0U;
#endif
}

uint32_t Protocol_GetMaxFrameHandleUs(void)
{
  return s_perf_frame_handle_us_max;
}
