/**
 * @file    protocol_reg.h
 * @brief   FOC/驱动相关寄存器映射：地址、访问属性、运行模式、故障位
 * @note    每个逻辑寄存器为 32bit（uint32 或 float 位型）；小端传输。
 */
#ifndef PROTOCOL_REG_H
#define PROTOCOL_REG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 逻辑寄存器最大索引（不含） */
#define REG_IDX_MAX 0x0090U

/**
 * @brief 寄存器访问属性
 */
typedef enum {
  REG_ACCESS_INVALID = 0,
  REG_ACCESS_RO = 1,
  REG_ACCESS_RW = 2,
  REG_ACCESS_WO = 3,
} reg_access_t;

/**
 * @brief 运行模式（写入 REG_OP_MODE）
 */
typedef enum {
  OP_MODE_OFF = 0,
  OP_MODE_FAULT = 1,
  OP_MODE_IDLE = 2,
  OP_MODE_CALIB_ENC = 3,
  OP_MODE_CALIB_OFFSET = 4,
  OP_MODE_TORQUE = 5,
  OP_MODE_SPEED = 6,
  OP_MODE_POSITION = 7,
  OP_MODE_VOLTAGE_OPEN = 8,
} op_mode_t;

/** @brief 构造 mode_wr_mask：允许 OP_MODE 值 v 时写 */
#define REG_MODE_BIT(v) (1u << (unsigned)(v))

/** @brief 常用组合 */
#define MODE_MASK_SAFE (REG_MODE_BIT(OP_MODE_OFF) | REG_MODE_BIT(OP_MODE_FAULT) | REG_MODE_BIT(OP_MODE_IDLE))
#define MODE_MASK_CALIB \
  (REG_MODE_BIT(OP_MODE_IDLE) | REG_MODE_BIT(OP_MODE_CALIB_ENC) | REG_MODE_BIT(OP_MODE_CALIB_OFFSET))
#define MODE_MASK_CLOSED_LOOP \
  (REG_MODE_BIT(OP_MODE_TORQUE) | REG_MODE_BIT(OP_MODE_SPEED) | REG_MODE_BIT(OP_MODE_POSITION))
#define MODE_MASK_ALL 0xFFFFFFFFu

/** @brief 速度环 / 位置环 PID 增益允许写入的运行模式（安全、标定、闭环） */
#define MODE_MASK_PID_TUNING (MODE_MASK_SAFE | MODE_MASK_CALIB | MODE_MASK_CLOSED_LOOP)

/* ---------- 0x0000 系统 ---------- */
#define REG_DEVICE_ID 0x0000U
#define REG_PROTO_VER_MIRROR 0x0001U
#define REG_UPTIME_MS 0x0002U
#define REG_COMM_RX_ERR 0x0003U
/** @brief 只写：写入 BOOT_IAP_REG_ARM_KEY 后将在应答发出后复位并进入 Bootloader IAP */
#define REG_SYS_BOOTLOADER_REQ 0x0004U
/** @brief 通讯任务总 tick 计数（2kHz） */
#define REG_PERF_COMM_TICKS 0x0005U
/** @brief UART 字节累计处理量 */
#define REG_PERF_UART_BYTES_TOTAL 0x0006U
/** @brief RTT 字节累计处理量 */
#define REG_PERF_RTT_BYTES_TOTAL 0x0007U
/** @brief 单 tick 处理字节峰值（UART+RTT） */
#define REG_PERF_MAX_BYTES_PER_TICK 0x0008U
/** @brief CommTask 单 tick 执行时长峰值（微秒） */
#define REG_PERF_MAX_TICK_US 0x0009U
/** @brief UART RX 环形溢出计数 */
#define REG_PERF_UART_RX_OVF 0x000AU
/** @brief UART TX 入队失败计数（环满） */
#define REG_PERF_UART_TX_DROP 0x000BU
/** @brief 协议帧处理时长峰值（微秒） */
#define REG_PERF_PROTO_MAX_US 0x000CU

/* ---------- 0x0010 模式与控制字 ---------- */
#define REG_OP_MODE 0x0010U
#define REG_CONTROL_WORD 0x0011U
#define REG_STATUS_WORD 0x0012U

/** @brief ControlWord 位（写入 REG_CONTROL_WORD） */
#define CW_BIT_ENABLE (1u << 0)
#define CW_BIT_QUICK_STOP (1u << 1)
#define CW_BIT_FAULT_RESET (1u << 2)

/** @brief StatusWord 位（只读） */
#define SW_BIT_READY (1u << 0)
#define SW_BIT_ENABLED (1u << 1)
#define SW_BIT_FAULT (1u << 2)
#define SW_BIT_VOLTAGE_OK (1u << 3)

/* ---------- 0x0020 FOC 设定（float 位型） ---------- */
#define REG_IQ_REF 0x0020U
#define REG_ID_REF 0x0021U
#define REG_VEL_REF 0x0022U
#define REG_POS_REF 0x0023U

/* ---------- 0x0040 FOC 反馈（桩） ---------- */
#define REG_IQ_MEAS 0x0040U
#define REG_ID_MEAS 0x0041U
#define REG_VEL_MEAS 0x0042U
#define REG_POS_MEAS 0x0043U
#define REG_ELEC_ANGLE_RAD 0x0044U

/* ---------- 0x0060 限制与保护 ---------- */
#define REG_I_MAX_A 0x0060U
#define REG_VBUS_MAX_V 0x0061U
#define REG_VBUS_MIN_V 0x0062U

/* ---------- 0x0070 速度环 PID（float 位型，与 FOC 速度环实现对接） ---------- */
#define REG_PID_SPEED_KP 0x0070U
#define REG_PID_SPEED_KI 0x0071U
#define REG_PID_SPEED_KD 0x0072U

/* ---------- 0x0073 位置环 PID（float 位型，与 FOC 位置环实现对接） ---------- */
#define REG_PID_POS_KP 0x0073U
#define REG_PID_POS_KI 0x0074U
#define REG_PID_POS_KD 0x0075U

/* ---------- 0x0080 故障 ---------- */
#define REG_FAULT_LIVE 0x0080U
#define REG_FAULT_LATCHED 0x0081U
#define REG_FAULT_HISTORY_0 0x0082U
#define REG_FAULT_HISTORY_1 0x0083U
#define REG_FAULT_HISTORY_2 0x0084U
#define REG_FAULT_HISTORY_3 0x0085U

/**
 * @brief 故障位掩码（与 REG_FAULT_* 内容一致）
 */
#define FAULT_NONE 0u
#define FAULT_OVERCURRENT (1u << 0)
#define FAULT_OVERVOLTAGE (1u << 1)
#define FAULT_UNDERVOLTAGE (1u << 2)
#define FAULT_DRIVER (1u << 3)
#define FAULT_ENCODER (1u << 4)
#define FAULT_HALL (1u << 5)
#define FAULT_OVERTEMP_MOTOR (1u << 6)
#define FAULT_OVERTEMP_INVERTER (1u << 7)
#define FAULT_PARAM (1u << 8)
#define FAULT_COMM_WDG (1u << 9)
#define FAULT_WATCHDOG (1u << 10)

typedef enum {
  REG_OK = 0,
  REG_ERR_RANGE = 1,
  REG_ERR_ACCESS = 2,
  REG_ERR_MODE = 3,
  REG_ERR_FAULT_ACTIVE = 4,
} reg_err_t;

/**
 * @brief 读单个逻辑寄存器
 */
reg_err_t Protocol_RegRead(uint16_t idx, uint32_t *out);

/**
 * @brief 写单个逻辑寄存器（校验 access / 模式 / 故障锁存策略）
 */
reg_err_t Protocol_RegWrite(uint16_t idx, uint32_t val);

/**
 * @brief 批量读连续寄存器，输出原始小端字节（len = count*4）
 */
reg_err_t Protocol_RegReadBlock(uint16_t start_idx, uint8_t count, uint8_t *out_bytes);

/**
 * @brief 批量写连续寄存器
 */
reg_err_t Protocol_RegWriteBlock(uint16_t start_idx, uint8_t count, const uint8_t *in_bytes);

/**
 * @brief 清除锁存故障位（受模式与安全策略约束）
 */
reg_err_t Protocol_RegFaultClear(uint32_t mask, uint32_t *latched_out);

#ifdef __cplusplus
}
#endif

#endif /* PROTOCOL_REG_H */
