/**
 * @file chartTypes.ts
 * @brief 监测曲线数据类型（与 App 监测逻辑共用）
 */

export type ChartRow = {
  t: number;
  iq: number;
  vel: number;
  pos: number;
  elec: number;
};

export type ChartRowNorm = ChartRow & { x: number };
