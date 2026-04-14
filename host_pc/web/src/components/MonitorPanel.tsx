/**
 * @file MonitorPanel.tsx
 * @brief 监测区：统计卡片 + 懒加载曲线（Recharts 独立分包）
 */

import { lazy, memo, Suspense, useCallback, type ChangeEvent, type ReactElement } from "react";
import type { ChartRowNorm } from "../chartTypes";
import { OP_MODE_NAMES } from "../protocol/registers";

const MonitorLineChart = lazy(async () => {
  const m = await import("./MonitorLineChart");
  return { default: m.MonitorLineChart };
});

function formatHexU32(n: number): string {
  return "0x" + (n >>> 0).toString(16).toUpperCase().padStart(8, "0");
}

export type MonitorPanelProps = {
  connected: boolean;
  monitorOn: boolean;
  intervalMs: number;
  chartDataNorm: ChartRowNorm[];
  live: {
    uptime: number;
    opMode: number;
    controlWord: number;
    statusWord: number;
    protoVer: number;
  };
  swBits: string;
  onToggleMonitor: () => void;
  onIntervalMsChange: (ms: number) => void;
  onClearChart: () => void;
};

function ChartFallback(): ReactElement {
  return (
    <div
      style={{
        display: "flex",
        alignItems: "center",
        justifyContent: "center",
        minHeight: 280,
        color: "var(--muted)",
        fontSize: "0.85rem",
      }}
    >
      加载图表组件…
    </div>
  );
}

function MonitorPanelInner({
  connected,
  monitorOn,
  intervalMs,
  chartDataNorm,
  live,
  swBits,
  onToggleMonitor,
  onIntervalMsChange,
  onClearChart,
}: MonitorPanelProps): ReactElement {
  const onIntervalInput = useCallback(
    (e: ChangeEvent<HTMLInputElement>) => {
      onIntervalMsChange(Number(e.target.value) || 100);
    },
    [onIntervalMsChange],
  );

  return (
    <section className="card chart-card">
      <h2>实时监测</h2>
      <div className="row">
        <button
          type="button"
          className={monitorOn ? "btn-danger" : "btn-primary"}
          disabled={!connected}
          onClick={onToggleMonitor}
        >
          {monitorOn ? "停止监测" : "开始监测"}
        </button>
        <div className="field">
          <label htmlFor="poll">轮询间隔 (ms)</label>
          <input
            id="poll"
            type="number"
            min={50}
            max={2000}
            step={10}
            value={intervalMs}
            disabled={monitorOn}
            onChange={onIntervalInput}
          />
        </div>
        <button type="button" className="btn-ghost" disabled={!connected} onClick={onClearChart}>
          清空曲线
        </button>
      </div>

      <div className="stat-grid">
        <div className="stat">
          <div className="k">PROTO_VER</div>
          <div className="v">0x{(live.protoVer & 0xff).toString(16).toUpperCase().padStart(2, "0")}</div>
        </div>
        <div className="stat">
          <div className="k">Uptime (ms)</div>
          <div className="v">{live.uptime}</div>
        </div>
        <div className="stat">
          <div className="k">OP_MODE</div>
          <div className="v">{OP_MODE_NAMES[live.opMode] ?? live.opMode}</div>
        </div>
        <div className="stat">
          <div className="k">CONTROL_WORD</div>
          <div className="v">{formatHexU32(live.controlWord)}</div>
        </div>
        <div className="stat">
          <div className="k">STATUS_WORD</div>
          <div className="v">{formatHexU32(live.statusWord)}</div>
        </div>
        <div className="stat">
          <div className="k">Bits</div>
          <div className="v" style={{ fontSize: "0.75rem" }}>
            {swBits || "—"}
          </div>
        </div>
      </div>

      <div className="chart-wrap">
        {monitorOn || chartDataNorm.length > 0 ? (
          <Suspense fallback={<ChartFallback />}>
            <MonitorLineChart data={chartDataNorm} />
          </Suspense>
        ) : (
          <div
            style={{
              display: "flex",
              alignItems: "center",
              justifyContent: "center",
              minHeight: 280,
              color: "var(--muted)",
              fontSize: "0.85rem",
            }}
          >
            点击「开始监测」后加载曲线组件（减小首屏体积）。
          </div>
        )}
      </div>
    </section>
  );
}

export const MonitorPanel = memo(MonitorPanelInner);
