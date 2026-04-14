/**
 * @file    boot_iap_request.c
 * @brief   TAMP BKP15 保存 IAP 请求魔数；软复位后由 Bootloader 读取并决定是否跳过静默跳转应用
 */
#include "boot_iap_request.h"
#include "phy.h"

#include "stm32g4xx_hal.h"

/** @brief 写入 TAMP 备份区，与 REG 密钥区分 */
#define BOOT_IAP_BKP_MAGIC 0xB00710ADu

/** @brief 使用 BKP15，降低与用户占用低序号备份寄存器的冲突 */
#define BOOT_IAP_BKP_REG (TAMP->BKP15R)

static volatile uint8_t s_arm_reset_after_ack;

/** @brief 由应用经备份寄存器请求 IAP 后，在 Bootloader 内抑制静默跳转（直至释放或超时） */
static uint8_t s_bl_suppress_silence_jump;
/** @brief s_bl_suppress_silence_jump 为真时的截止时间（HAL_GetTick） */
static uint32_t s_bl_suppress_deadline_ms;

/** @brief 抑制静默跳转的最长时间（毫秒），超时后自动恢复与普通上电一致 */
#define BOOT_IAP_SUPPRESS_SILENCE_MS 120000U

static void backup_access_enable(void)
{
  __HAL_RCC_PWR_CLK_ENABLE();
  HAL_PWR_EnableBkUpAccess();
  __HAL_RCC_RTCAPB_CLK_ENABLE();
}

static void write_bkp_magic_and_reset(void)
{
  backup_access_enable();
  BOOT_IAP_BKP_REG = BOOT_IAP_BKP_MAGIC;
  __DSB();
  NVIC_SystemReset();
  for (;;) {
  }
}

void BootIapRequest_ArmForResetAfterAck(void)
{
  s_arm_reset_after_ack = 1U;
}

void BootIapRequest_PollExecute(void)
{
  if (s_arm_reset_after_ack == 0U) {
    return;
  }
  Phy_Uart_TxWaitIdle();
  write_bkp_magic_and_reset();
}

uint8_t BootIapRequest_ConsumeIfPending(void)
{
  backup_access_enable();
  uint32_t v = BOOT_IAP_BKP_REG;
  if (v != BOOT_IAP_BKP_MAGIC) {
    return 0U;
  }
  BOOT_IAP_BKP_REG = 0U;
  __DSB();
  s_bl_suppress_silence_jump = 1U;
  s_bl_suppress_deadline_ms = HAL_GetTick() + BOOT_IAP_SUPPRESS_SILENCE_MS;
  return 1U;
}

uint8_t BootIapRequest_SilenceJumpSuppressed(void)
{
  if (s_bl_suppress_silence_jump == 0U) {
    return 0U;
  }
  uint32_t now = HAL_GetTick();
  if ((int32_t)(now - s_bl_suppress_deadline_ms) >= 0) {
    s_bl_suppress_silence_jump = 0U;
    return 0U;
  }
  return 1U;
}

void BootIapRequest_ReleaseSilenceJumpSuppress(void)
{
  s_bl_suppress_silence_jump = 0U;
}
