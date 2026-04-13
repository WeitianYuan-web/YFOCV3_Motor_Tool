/**
 * @file registers.ts
 * @brief 与 firmware App/Comm/protocol_reg.h 对齐的寄存器地址与位定义
 */

export const REG_DEVICE_ID = 0x0000;
export const REG_PROTO_VER_MIRROR = 0x0001;
export const REG_UPTIME_MS = 0x0002;
export const REG_COMM_RX_ERR = 0x0003;

export const REG_OP_MODE = 0x0010;
export const REG_CONTROL_WORD = 0x0011;
export const REG_STATUS_WORD = 0x0012;

export const REG_IQ_REF = 0x0020;
export const REG_ID_REF = 0x0021;
export const REG_VEL_REF = 0x0022;
export const REG_POS_REF = 0x0023;

export const REG_IQ_MEAS = 0x0040;
export const REG_ID_MEAS = 0x0041;
export const REG_VEL_MEAS = 0x0042;
export const REG_POS_MEAS = 0x0043;
export const REG_ELEC_ANGLE_RAD = 0x0044;

export const REG_FAULT_LIVE = 0x0080;
export const REG_FAULT_LATCHED = 0x0081;

export const CW_BIT_ENABLE = 1 << 0;
export const CW_BIT_QUICK_STOP = 1 << 1;
export const CW_BIT_FAULT_RESET = 1 << 2;

export const SW_BIT_READY = 1 << 0;
export const SW_BIT_ENABLED = 1 << 1;
export const SW_BIT_FAULT = 1 << 2;
export const SW_BIT_VOLTAGE_OK = 1 << 3;

export const OP_MODE_NAMES: Record<number, string> = {
  0: "OFF",
  1: "FAULT",
  2: "IDLE",
  3: "CALIB_ENC",
  4: "CALIB_OFFSET",
  5: "TORQUE",
  6: "SPEED",
  7: "POSITION",
  8: "VOLTAGE_OPEN",
};
