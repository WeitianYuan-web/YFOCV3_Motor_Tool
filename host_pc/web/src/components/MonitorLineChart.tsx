/**
 * @file MonitorLineChart.tsx
 * @brief Recharts 曲线（单独 chunk，按需加载以减小首包）
 */

import { memo, type ReactElement } from "react";
import {
  CartesianGrid,
  Legend,
  Line,
  LineChart,
  ResponsiveContainer,
  Tooltip,
  XAxis,
  YAxis,
} from "recharts";
import type { ChartRowNorm } from "../chartTypes";

export type MonitorLineChartProps = {
  data: ChartRowNorm[];
};

function MonitorLineChartInner({ data }: MonitorLineChartProps): ReactElement {
  return (
    <ResponsiveContainer width="100%" height="100%">
      <LineChart data={data} margin={{ top: 8, right: 12, left: 0, bottom: 0 }}>
        <CartesianGrid stroke="rgba(255,255,255,0.06)" vertical={false} />
        <XAxis dataKey="x" tick={{ fill: "#8b93a7", fontSize: 11 }} unit="s" />
        <YAxis tick={{ fill: "#8b93a7", fontSize: 11 }} width={44} />
        <Tooltip
          contentStyle={{
            background: "#161a21",
            border: "1px solid rgba(255,255,255,0.1)",
            borderRadius: 8,
          }}
        />
        <Legend wrapperStyle={{ fontSize: 12 }} />
        <Line type="monotone" dataKey="iq" name="Iq (A)" stroke="#3dd6c6" dot={false} strokeWidth={2} isAnimationActive={false} />
        <Line type="monotone" dataKey="vel" name="速度" stroke="#7c9cff" dot={false} strokeWidth={2} isAnimationActive={false} />
        <Line type="monotone" dataKey="pos" name="位置" stroke="#e0b35a" dot={false} strokeWidth={2} isAnimationActive={false} />
        <Line type="monotone" dataKey="elec" name="电角 (rad)" stroke="#c792ea" dot={false} strokeWidth={2} isAnimationActive={false} />
      </LineChart>
    </ResponsiveContainer>
  );
}

export const MonitorLineChart = memo(MonitorLineChartInner);
