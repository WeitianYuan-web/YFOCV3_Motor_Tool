/**
 * @file MonitorLineChart.tsx
 * @brief 实时曲线（Recharts）：支持 Brush 区间选择、滚轮缩放、重置缩放。
 */

import { memo, useCallback, useEffect, useRef, useState, type ReactElement } from "react";
import {
  Brush,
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

/** @brief Brush 控制状态（null = 未缩放，始终跟随最新数据） */
type BrushState = { startIndex: number; endIndex: number } | null;

function MonitorLineChartInner({ data }: MonitorLineChartProps): ReactElement {
  const containerRef = useRef<HTMLDivElement>(null);
  const [brush, setBrush] = useState<BrushState>(null);

  /* 数据清空时自动重置缩放 */
  useEffect(() => {
    if (data.length === 0) setBrush(null);
  }, [data.length]);

  /* 计算实际索引：null → 全量显示最新 */
  const startIndex = brush?.startIndex ?? 0;
  const endIndex = brush?.endIndex ?? Math.max(0, data.length - 1);

  /* 是否处于缩放状态（用于决定是否显示"重置"按钮） */
  const isZoomed =
    brush !== null && (brush.startIndex > 0 || brush.endIndex < data.length - 1);

  const resetZoom = useCallback(() => setBrush(null), []);

  /* Brush 拖拽回调 */
  const onBrushChange = useCallback(
    (range: { startIndex?: number; endIndex?: number }) => {
      const s = range.startIndex ?? 0;
      const e = range.endIndex ?? Math.max(0, data.length - 1);
      setBrush({ startIndex: s, endIndex: e });
    },
    [data.length],
  );

  /**
   * @brief 滚轮缩放：在当前可见区间中心放大/缩小。
   * @note  使用非 passive 监听器以支持 preventDefault()（阻止页面滚动）。
   */
  const handleWheel = useCallback(
    (e: WheelEvent) => {
      e.preventDefault();
      const len = data.length;
      if (len < 3) return;

      const curStart = brush?.startIndex ?? 0;
      const curEnd = brush?.endIndex ?? len - 1;
      const range = curEnd - curStart;

      /* 滚轮向下 = 缩小（factor > 1），向上 = 放大（factor < 1） */
      const factor = e.deltaY > 0 ? 1.3 : 0.77;
      const center = (curStart + curEnd) / 2;
      const newHalf = Math.max(1, (range * factor) / 2);

      const newStart = Math.max(0, Math.round(center - newHalf));
      const newEnd = Math.min(len - 1, Math.round(center + newHalf));

      if (newEnd > newStart) {
        setBrush({ startIndex: newStart, endIndex: newEnd });
      }
    },
    [data.length, brush],
  );

  useEffect(() => {
    const el = containerRef.current;
    if (!el) return;
    el.addEventListener("wheel", handleWheel, { passive: false });
    return () => el.removeEventListener("wheel", handleWheel);
  }, [handleWheel]);

  return (
    <div ref={containerRef} style={{ width: "100%", height: "100%", position: "relative" }}>
      {/* 顶部工具栏：操作说明 + 重置按钮 */}
      <div
        style={{
          position: "absolute",
          top: 4,
          right: 8,
          zIndex: 10,
          display: "flex",
          gap: 8,
          alignItems: "center",
          fontSize: "0.67rem",
          color: "rgba(139,147,167,0.55)",
          pointerEvents: "none",
          userSelect: "none",
        }}
      >
        {!isZoomed && <span>滚轮缩放 · 拖拽时间轴选区 · 松开后平移</span>}
        {isZoomed && (
          <button
            onClick={resetZoom}
            style={{
              pointerEvents: "auto",
              fontSize: "0.68rem",
              padding: "2px 8px",
              background: "rgba(255,255,255,0.07)",
              border: "1px solid rgba(255,255,255,0.15)",
              borderRadius: 5,
              color: "#8b93a7",
              cursor: "pointer",
              lineHeight: 1.4,
            }}
          >
            重置缩放
          </button>
        )}
      </div>

      <ResponsiveContainer width="100%" height="100%">
        <LineChart data={data} margin={{ top: 18, right: 16, left: 0, bottom: 0 }}>
          <CartesianGrid stroke="rgba(255,255,255,0.06)" vertical={false} />
          <XAxis
            dataKey="x"
            tick={{ fill: "#8b93a7", fontSize: 11 }}
            unit="s"
            type="number"
            domain={["auto", "auto"]}
            allowDataOverflow
          />
          <YAxis tick={{ fill: "#8b93a7", fontSize: 11 }} width={44} />
          <Tooltip
            contentStyle={{
              background: "#161a21",
              border: "1px solid rgba(255,255,255,0.1)",
              borderRadius: 8,
              fontSize: 12,
            }}
            formatter={(v: number) => v.toFixed(4)}
          />
          <Legend wrapperStyle={{ fontSize: 12, paddingBottom: 2 }} />
          <Line
            type="monotone"
            dataKey="iq"
            name="Iq (A)"
            stroke="#3dd6c6"
            dot={false}
            strokeWidth={2}
            isAnimationActive={false}
          />
          <Line
            type="monotone"
            dataKey="vel"
            name="速度"
            stroke="#7c9cff"
            dot={false}
            strokeWidth={2}
            isAnimationActive={false}
          />
          <Line
            type="monotone"
            dataKey="pos"
            name="位置"
            stroke="#e0b35a"
            dot={false}
            strokeWidth={2}
            isAnimationActive={false}
          />
          <Line
            type="monotone"
            dataKey="elec"
            name="电角 (rad)"
            stroke="#c792ea"
            dot={false}
            strokeWidth={2}
            isAnimationActive={false}
          />
          {/* Brush：时间轴选区，可拖拽边缘调整范围，拖拽内部平移 */}
          <Brush
            dataKey="x"
            height={22}
            stroke="rgba(255,255,255,0.12)"
            fill="rgba(22,26,33,0.9)"
            travellerWidth={8}
            startIndex={startIndex}
            endIndex={endIndex}
            onChange={onBrushChange}
          />
        </LineChart>
      </ResponsiveContainer>
    </div>
  );
}

export const MonitorLineChart = memo(MonitorLineChartInner);
