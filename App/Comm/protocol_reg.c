/**
 * @file    protocol_reg.c
 * @brief   寄存器描述表、桩存储、模式/故障/访问校验
 */
#include "protocol_reg.h"
#include "boot_iap_request.h"
#include "comm_task.h"
#include "comm_config.h"
#include "phy.h"
#include "protocol.h"
#include "transport.h"

#include "stm32g4xx_hal.h"

#include <string.h>

static uint32_t s_reg[REG_IDX_MAX];

static uint8_t s_acc[REG_IDX_MAX];
static uint32_t s_mm[REG_IDX_MAX];

static void desc_init(void)
{
  static uint8_t done;
  if (done) {
    return;
  }
  done = 1U;
  memset(s_acc, 0, sizeof(s_acc));
  memset(s_mm, 0, sizeof(s_mm));

  s_acc[REG_DEVICE_ID] = REG_ACCESS_RO;
  s_acc[REG_PROTO_VER_MIRROR] = REG_ACCESS_RO;
  s_acc[REG_UPTIME_MS] = REG_ACCESS_RO;
  s_acc[REG_COMM_RX_ERR] = REG_ACCESS_RO;
  s_acc[REG_PERF_COMM_TICKS] = REG_ACCESS_RO;
  s_acc[REG_PERF_UART_BYTES_TOTAL] = REG_ACCESS_RO;
  s_acc[REG_PERF_RTT_BYTES_TOTAL] = REG_ACCESS_RO;
  s_acc[REG_PERF_MAX_BYTES_PER_TICK] = REG_ACCESS_RO;
  s_acc[REG_PERF_MAX_TICK_US] = REG_ACCESS_RO;
  s_acc[REG_PERF_UART_RX_OVF] = REG_ACCESS_RO;
  s_acc[REG_PERF_UART_TX_DROP] = REG_ACCESS_RO;
  s_acc[REG_PERF_PROTO_MAX_US] = REG_ACCESS_RO;

  s_acc[REG_SYS_BOOTLOADER_REQ] = REG_ACCESS_WO;
  s_mm[REG_SYS_BOOTLOADER_REQ] = MODE_MASK_SAFE;

  s_acc[REG_OP_MODE] = REG_ACCESS_RW;
  s_mm[REG_OP_MODE] = MODE_MASK_SAFE | MODE_MASK_CALIB | MODE_MASK_CLOSED_LOOP | REG_MODE_BIT(OP_MODE_VOLTAGE_OPEN);

  s_acc[REG_CONTROL_WORD] = REG_ACCESS_RW;
  s_mm[REG_CONTROL_WORD] = MODE_MASK_ALL;

  s_acc[REG_STATUS_WORD] = REG_ACCESS_RO;

  s_acc[REG_IQ_REF] = REG_ACCESS_RW;
  s_mm[REG_IQ_REF] = MODE_MASK_CLOSED_LOOP | REG_MODE_BIT(OP_MODE_VOLTAGE_OPEN);
  s_acc[REG_ID_REF] = REG_ACCESS_RW;
  s_mm[REG_ID_REF] = s_mm[REG_IQ_REF];
  s_acc[REG_VEL_REF] = REG_ACCESS_RW;
  s_mm[REG_VEL_REF] = MODE_MASK_CLOSED_LOOP;
  s_acc[REG_POS_REF] = REG_ACCESS_RW;
  s_mm[REG_POS_REF] = REG_MODE_BIT(OP_MODE_POSITION);

  s_acc[REG_IQ_MEAS] = REG_ACCESS_RO;
  s_acc[REG_ID_MEAS] = REG_ACCESS_RO;
  s_acc[REG_VEL_MEAS] = REG_ACCESS_RO;
  s_acc[REG_POS_MEAS] = REG_ACCESS_RO;
  s_acc[REG_ELEC_ANGLE_RAD] = REG_ACCESS_RO;

  s_acc[REG_I_MAX_A] = REG_ACCESS_RW;
  s_mm[REG_I_MAX_A] = MODE_MASK_CALIB | MODE_MASK_SAFE;
  s_acc[REG_VBUS_MAX_V] = REG_ACCESS_RW;
  s_mm[REG_VBUS_MAX_V] = MODE_MASK_CALIB | MODE_MASK_SAFE;
  s_acc[REG_VBUS_MIN_V] = REG_ACCESS_RW;
  s_mm[REG_VBUS_MIN_V] = MODE_MASK_CALIB | MODE_MASK_SAFE;

  s_acc[REG_PID_SPEED_KP] = REG_ACCESS_RW;
  s_mm[REG_PID_SPEED_KP] = MODE_MASK_PID_TUNING;
  s_acc[REG_PID_SPEED_KI] = REG_ACCESS_RW;
  s_mm[REG_PID_SPEED_KI] = MODE_MASK_PID_TUNING;
  s_acc[REG_PID_SPEED_KD] = REG_ACCESS_RW;
  s_mm[REG_PID_SPEED_KD] = MODE_MASK_PID_TUNING;
  s_acc[REG_PID_POS_KP] = REG_ACCESS_RW;
  s_mm[REG_PID_POS_KP] = MODE_MASK_PID_TUNING;
  s_acc[REG_PID_POS_KI] = REG_ACCESS_RW;
  s_mm[REG_PID_POS_KI] = MODE_MASK_PID_TUNING;
  s_acc[REG_PID_POS_KD] = REG_ACCESS_RW;
  s_mm[REG_PID_POS_KD] = MODE_MASK_PID_TUNING;

  s_acc[REG_FAULT_LIVE] = REG_ACCESS_RO;
  s_acc[REG_FAULT_LATCHED] = REG_ACCESS_RO;
  s_acc[REG_FAULT_HISTORY_0] = REG_ACCESS_RO;
  s_acc[REG_FAULT_HISTORY_1] = REG_ACCESS_RO;
  s_acc[REG_FAULT_HISTORY_2] = REG_ACCESS_RO;
  s_acc[REG_FAULT_HISTORY_3] = REG_ACCESS_RO;

  s_reg[REG_OP_MODE] = OP_MODE_IDLE;
  s_reg[REG_CONTROL_WORD] = 0U;
  s_reg[REG_I_MAX_A] = 0x3F800000u; /* 1.0f */
  s_reg[REG_VBUS_MAX_V] = 0x42480000u; /* 50.0f */
  s_reg[REG_VBUS_MIN_V] = 0x41200000u; /* 10.0f */
}

static uint32_t compute_status_word(void)
{
  uint32_t sw = SW_BIT_VOLTAGE_OK;
  uint32_t om = s_reg[REG_OP_MODE];
  uint32_t cw = s_reg[REG_CONTROL_WORD];
  if (s_reg[REG_FAULT_LATCHED] != 0U) {
    sw |= SW_BIT_FAULT;
  } else {
    sw |= SW_BIT_READY;
  }
  if ((cw & CW_BIT_ENABLE) != 0U && (om == OP_MODE_TORQUE || om == OP_MODE_SPEED || om == OP_MODE_POSITION)) {
    sw |= SW_BIT_ENABLED;
  }
  return sw;
}

static reg_err_t check_write_policy(uint16_t idx, uint32_t val)
{
  (void)val;
  desc_init();
  if (idx >= REG_IDX_MAX || s_acc[idx] == REG_ACCESS_INVALID) {
    return REG_ERR_RANGE;
  }
  if (s_acc[idx] == REG_ACCESS_RO) {
    return REG_ERR_ACCESS;
  }

  uint32_t om = s_reg[REG_OP_MODE];
  if (om > 31U) {
    om = OP_MODE_FAULT;
  }

  if (s_reg[REG_FAULT_LATCHED] != 0U) {
    if (idx != REG_CONTROL_WORD && idx != REG_OP_MODE) {
      return REG_ERR_FAULT_ACTIVE;
    }
  }

  if (s_acc[idx] == REG_ACCESS_RW || s_acc[idx] == REG_ACCESS_WO) {
    if ((s_mm[idx] & (1u << om)) == 0U) {
      return REG_ERR_MODE;
    }
  }

  if (idx == REG_OP_MODE) {
    uint32_t new_m = val;
    if (new_m > (uint32_t)OP_MODE_VOLTAGE_OPEN) {
      return REG_ERR_RANGE;
    }
    if ((new_m == OP_MODE_CALIB_ENC || new_m == OP_MODE_CALIB_OFFSET) &&
        (s_reg[REG_CONTROL_WORD] & CW_BIT_ENABLE) != 0U) {
      return REG_ERR_MODE;
    }
  }

  return REG_OK;
}

reg_err_t Protocol_RegRead(uint16_t idx, uint32_t *out)
{
  if (out == NULL) {
    return REG_ERR_RANGE;
  }
  desc_init();
  if (idx >= REG_IDX_MAX || s_acc[idx] == REG_ACCESS_INVALID) {
    return REG_ERR_RANGE;
  }
  if (s_acc[idx] == REG_ACCESS_WO) {
    return REG_ERR_ACCESS;
  }

  switch (idx) {
    case REG_DEVICE_ID:
      *out = 0xB4314734u;
      break;
    case REG_PROTO_VER_MIRROR:
      *out = (uint32_t)COMM_PROTO_VER;
      break;
    case REG_UPTIME_MS:
      *out = HAL_GetTick();
      break;
    case REG_COMM_RX_ERR:
      *out = Transport_GetRxErrorCount();
      break;
    case REG_PERF_COMM_TICKS:
      *out = CommTask_GetTickCount();
      break;
    case REG_PERF_UART_BYTES_TOTAL:
      *out = CommTask_GetUartBytesTotal();
      break;
    case REG_PERF_RTT_BYTES_TOTAL:
      *out = CommTask_GetRttBytesTotal();
      break;
    case REG_PERF_MAX_BYTES_PER_TICK:
      *out = CommTask_GetMaxBytesPerTick();
      break;
    case REG_PERF_MAX_TICK_US:
      *out = CommTask_GetMaxTickTimeUs();
      break;
    case REG_PERF_UART_RX_OVF:
      *out = Phy_Uart_GetRxOverflowCount();
      break;
    case REG_PERF_UART_TX_DROP:
      *out = Phy_Uart_GetTxDropCount();
      break;
    case REG_PERF_PROTO_MAX_US:
      *out = Protocol_GetMaxFrameHandleUs();
      break;
    case REG_STATUS_WORD:
      *out = compute_status_word();
      break;
    case REG_FAULT_LIVE:
      *out = s_reg[REG_FAULT_LATCHED]; /* 桩：与锁存同步，后续可接实时比较器 */
      break;
    default:
      *out = s_reg[idx];
      break;
  }
  return REG_OK;
}

reg_err_t Protocol_RegWrite(uint16_t idx, uint32_t val)
{
  reg_err_t e = check_write_policy(idx, val);
  if (e != REG_OK) {
    return e;
  }

  if (idx == REG_CONTROL_WORD) {
    if ((val & CW_BIT_FAULT_RESET) != 0U) {
      s_reg[REG_FAULT_LATCHED] = 0U;
      if (s_reg[REG_OP_MODE] == OP_MODE_FAULT) {
        s_reg[REG_OP_MODE] = OP_MODE_IDLE;
      }
    }
    s_reg[REG_CONTROL_WORD] = val;
    return REG_OK;
  }

  if (idx == REG_OP_MODE) {
    s_reg[REG_OP_MODE] = val;
    return REG_OK;
  }

  if (idx == REG_SYS_BOOTLOADER_REQ) {
    if (val != BOOT_IAP_REG_ARM_KEY) {
      return REG_ERR_RANGE;
    }
    BootIapRequest_ArmForResetAfterAck();
    return REG_OK;
  }

  if (s_acc[idx] == REG_ACCESS_WO || s_acc[idx] == REG_ACCESS_RW) {
    s_reg[idx] = val;
    return REG_OK;
  }
  return REG_ERR_ACCESS;
}

reg_err_t Protocol_RegReadBlock(uint16_t start_idx, uint8_t count, uint8_t *out_bytes)
{
  if (out_bytes == NULL || count == 0U) {
    return REG_ERR_RANGE;
  }
  uint32_t need = (uint32_t)count * 4U;
  if (need > (uint32_t)(COMM_MAX_PAYLOAD - 2U)) {
    return REG_ERR_RANGE;
  }
  for (uint8_t i = 0U; i < count; i++) {
    uint32_t v;
    reg_err_t e = Protocol_RegRead((uint16_t)(start_idx + i), &v);
    if (e != REG_OK) {
      return e;
    }
    out_bytes[(uint32_t)i * 4U + 0U] = (uint8_t)(v & 0xFFU);
    out_bytes[(uint32_t)i * 4U + 1U] = (uint8_t)((v >> 8U) & 0xFFU);
    out_bytes[(uint32_t)i * 4U + 2U] = (uint8_t)((v >> 16U) & 0xFFU);
    out_bytes[(uint32_t)i * 4U + 3U] = (uint8_t)((v >> 24U) & 0xFFU);
  }
  return REG_OK;
}

reg_err_t Protocol_RegWriteBlock(uint16_t start_idx, uint8_t count, const uint8_t *in_bytes)
{
  if (in_bytes == NULL || count == 0U) {
    return REG_ERR_RANGE;
  }
  if ((uint32_t)count * 4U > (uint32_t)(COMM_MAX_PAYLOAD - 3U)) {
    return REG_ERR_RANGE;
  }
  for (uint8_t i = 0U; i < count; i++) {
    uint32_t v = (uint32_t)in_bytes[(uint32_t)i * 4U + 0U] | ((uint32_t)in_bytes[(uint32_t)i * 4U + 1U] << 8U) |
                 ((uint32_t)in_bytes[(uint32_t)i * 4U + 2U] << 16U) | ((uint32_t)in_bytes[(uint32_t)i * 4U + 3U] << 24U);
    reg_err_t e = Protocol_RegWrite((uint16_t)(start_idx + i), v);
    if (e != REG_OK) {
      return e;
    }
  }
  return REG_OK;
}

reg_err_t Protocol_RegFaultClear(uint32_t mask, uint32_t *latched_out)
{
  desc_init();
  uint32_t om = s_reg[REG_OP_MODE];
  if (om != OP_MODE_OFF && om != OP_MODE_IDLE && om != OP_MODE_FAULT) {
    return REG_ERR_MODE;
  }
  s_reg[REG_FAULT_LATCHED] &= ~mask;
  if (latched_out != NULL) {
    *latched_out = s_reg[REG_FAULT_LATCHED];
  }
  return REG_OK;
}
