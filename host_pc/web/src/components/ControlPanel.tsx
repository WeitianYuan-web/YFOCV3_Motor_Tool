/**
 * @file ControlPanel.tsx
 * @brief 驱动控制：模式 / ControlWord / 电流·速度·位置给定（与 protocol_reg 一致）
 */

import { memo, useCallback, useEffect, useState, type ChangeEvent, type ReactElement } from "react";
import { appendLog } from "../logStore";
import { ProtocolError } from "../protocol/bxiLink";
import {
  CW_BIT_ENABLE,
  CW_BIT_QUICK_STOP,
  OP_MODE_NAMES,
  REG_ID_REF,
  REG_IQ_REF,
  REG_POS_REF,
  REG_VEL_REF,
} from "../protocol/registers";

/** @brief 与 App 中 live.pid 一致，便于「从设备刷新」回填 */
export type PidSnapshot = {
  speedKp: number;
  speedKi: number;
  speedKd: number;
  posKp: number;
  posKi: number;
  posKd: number;
};

export type ControlPanelProps = {
  connected: boolean;
  opMode: number;
  controlWord: number;
  pidSnapshot: PidSnapshot;
  /** @brief 写入后由父组件刷新寄存器快照 */
  onApplyOpMode: (mode: number) => Promise<void>;
  onApplyControlWord: (cw: number) => Promise<void>;
  onQuickIdle: () => Promise<void>;
  onFaultReset: () => Promise<void>;
  onRefresh: () => Promise<void>;
  /** @brief 按 float 小端位型写入单个 0x002x 设定寄存器 */
  onApplyFloatReg: (reg: number, name: string, value: number) => Promise<void>;
  onApplySpeedPid: (kp: number, ki: number, kd: number) => Promise<void>;
  onApplyPosPid: (kp: number, ki: number, kd: number) => Promise<void>;
};

function opModeOptions(): { value: number; label: string }[] {
  return Object.entries(OP_MODE_NAMES)
    .map(([k, label]) => ({ value: Number(k), label }))
    .sort((a, b) => a.value - b.value);
}

function ControlPanelInner({
  connected,
  opMode,
  controlWord,
  pidSnapshot,
  onApplyOpMode,
  onApplyControlWord,
  onQuickIdle,
  onFaultReset,
  onRefresh,
  onApplyFloatReg,
  onApplySpeedPid,
  onApplyPosPid,
}: ControlPanelProps): ReactElement {
  const [opDraft, setOpDraft] = useState(opMode);
  const [cwDraft, setCwDraft] = useState(controlWord);
  const [spdKpDraft, setSpdKpDraft] = useState("0");
  const [spdKiDraft, setSpdKiDraft] = useState("0");
  const [spdKdDraft, setSpdKdDraft] = useState("0");
  const [posKpDraft, setPosKpDraft] = useState("0");
  const [posKiDraft, setPosKiDraft] = useState("0");
  const [posKdDraft, setPosKdDraft] = useState("0");
  const [iqDraft, setIqDraft] = useState("0");
  const [idDraft, setIdDraft] = useState("0");
  const [velDraft, setVelDraft] = useState("0");
  const [posDraft, setPosDraft] = useState("0");
  const [busy, setBusy] = useState(false);

  useEffect(() => {
    setOpDraft(opMode);
  }, [opMode]);

  useEffect(() => {
    setCwDraft(controlWord);
  }, [controlWord]);

  useEffect(() => {
    const p = pidSnapshot;
    setSpdKpDraft(String(p.speedKp));
    setSpdKiDraft(String(p.speedKi));
    setSpdKdDraft(String(p.speedKd));
    setPosKpDraft(String(p.posKp));
    setPosKiDraft(String(p.posKi));
    setPosKdDraft(String(p.posKd));
  }, [
    pidSnapshot.speedKp,
    pidSnapshot.speedKi,
    pidSnapshot.speedKd,
    pidSnapshot.posKp,
    pidSnapshot.posKi,
    pidSnapshot.posKd,
  ]);

  const run = useCallback(
    async (fn: () => Promise<void>) => {
      if (!connected) {
        return;
      }
      setBusy(true);
      try {
        await fn();
        await onRefresh();
      } catch (e) {
        const msg = e instanceof Error ? e.message : String(e);
        appendLog(`控制命令失败: ${msg}`);
        if (e instanceof ProtocolError && e.errCode !== undefined) {
          appendLog(`协议错误码: 0x${e.errCode.toString(16)}`);
        }
      } finally {
        setBusy(false);
      }
    },
    [connected, onRefresh],
  );

  const onCwBit = useCallback((mask: number, checked: boolean) => {
    setCwDraft((prev) => (checked ? prev | mask : prev & ~mask));
  }, []);

  const onOpSelect = useCallback((e: ChangeEvent<HTMLSelectElement>) => {
    setOpDraft(Number(e.target.value));
  }, []);

  const parseFloatLocal = (s: string): number | null => {
    const v = Number.parseFloat(s.replace(",", "."));
    return Number.isFinite(v) ? v : null;
  };

  const disabled = !connected || busy;

  return (
    <section className="card control-panel-card">
      <h2>运行控制</h2>
      <p className="hint" style={{ marginTop: 0 }}>
        通过 <code>REG_WRITE</code> 修改模式与控制量；写入受固件 <strong>OP_MODE 与 mode mask</strong> 约束（例如{" "}
        <code>POS_REF</code> 仅在位置模式可写，<code>VEL_REF</code> 在闭环速度/扭矩/位置等组合下可写，详见{" "}
        <code>protocol_reg.c</code>）。与实时监测共用串口时会自动排队。
      </p>
      <p className="hint" style={{ marginTop: "0.35rem" }}>
        <strong>PID</strong>：<code>0x0070–0x0075</code> 为速度环 / 位置环 Kp、Ki、Kd（float）；写入受{" "}
        <code>MODE_MASK_PID_TUNING</code> 约束。FOC 算法需主动读取这些寄存器才会生效（当前为协议侧存储）。
      </p>

      <div className="row" style={{ marginTop: "0.65rem" }}>
        <button type="button" className="btn-ghost" disabled={disabled} onClick={() => void run(onRefresh)}>
          从设备刷新
        </button>
        <button type="button" className="btn-ghost" disabled={disabled} onClick={() => void run(onQuickIdle)}>
          快捷：IDLE + 去使能
        </button>
        <button type="button" className="btn-ghost" disabled={disabled} onClick={() => void run(onFaultReset)}>
          清除故障位
        </button>
      </div>

      <div className="row" style={{ marginTop: "1rem" }}>
        <div className="field">
          <label htmlFor="opmode">OP_MODE（切换模式）</label>
          <select id="opmode" value={opDraft} disabled={disabled} onChange={onOpSelect}>
            {opModeOptions().map(({ value, label }) => (
              <option key={value} value={value}>
                {value}: {label}
              </option>
            ))}
          </select>
        </div>
        <button
          type="button"
          className="btn-primary"
          disabled={disabled}
          onClick={() => void run(() => onApplyOpMode(opDraft))}
        >
          写入模式
        </button>
      </div>

      <div className="control-cw-block">
        <div className="control-cw-label">ControlWord</div>
        <div className="control-cw-row">
          <label className="cw-check">
            <input
              type="checkbox"
              checked={(cwDraft & CW_BIT_ENABLE) !== 0}
              disabled={disabled}
              onChange={(e) => onCwBit(CW_BIT_ENABLE, e.target.checked)}
            />
            使能
          </label>
          <label className="cw-check">
            <input
              type="checkbox"
              checked={(cwDraft & CW_BIT_QUICK_STOP) !== 0}
              disabled={disabled}
              onChange={(e) => onCwBit(CW_BIT_QUICK_STOP, e.target.checked)}
            />
            Quick stop
          </label>
          <button
            type="button"
            className="btn-primary"
            disabled={disabled}
            onClick={() => void run(() => onApplyControlWord(cwDraft))}
          >
            写入 ControlWord
          </button>
        </div>
      </div>

      <div className="control-setpoints-hd">PID（一次 REG_WRITE 连续 3 个 u32）</div>
      <div className="control-pid-block">
        <div className="control-pid-title">速度环 0x0070–0x0072</div>
        <div className="control-pid-grid">
          <div className="field">
            <label htmlFor="spd-kp">Kp</label>
            <input
              id="spd-kp"
              type="text"
              inputMode="decimal"
              value={spdKpDraft}
              disabled={disabled}
              onChange={(e) => setSpdKpDraft(e.target.value)}
            />
          </div>
          <div className="field">
            <label htmlFor="spd-ki">Ki</label>
            <input
              id="spd-ki"
              type="text"
              inputMode="decimal"
              value={spdKiDraft}
              disabled={disabled}
              onChange={(e) => setSpdKiDraft(e.target.value)}
            />
          </div>
          <div className="field">
            <label htmlFor="spd-kd">Kd</label>
            <input
              id="spd-kd"
              type="text"
              inputMode="decimal"
              value={spdKdDraft}
              disabled={disabled}
              onChange={(e) => setSpdKdDraft(e.target.value)}
            />
          </div>
          <button
            type="button"
            className="btn-primary"
            disabled={disabled}
            style={{ gridColumn: "1 / -1" }}
            onClick={() => {
              const kp = parseFloatLocal(spdKpDraft);
              const ki = parseFloatLocal(spdKiDraft);
              const kd = parseFloatLocal(spdKdDraft);
              if (kp !== null && ki !== null && kd !== null) {
                void run(() => onApplySpeedPid(kp, ki, kd));
              }
            }}
          >
            写入速度环 PID
          </button>
        </div>

        <div className="control-pid-title" style={{ marginTop: "0.85rem" }}>
          位置环 0x0073–0x0075
        </div>
        <div className="control-pid-grid">
          <div className="field">
            <label htmlFor="pos-kp">Kp</label>
            <input
              id="pos-kp"
              type="text"
              inputMode="decimal"
              value={posKpDraft}
              disabled={disabled}
              onChange={(e) => setPosKpDraft(e.target.value)}
            />
          </div>
          <div className="field">
            <label htmlFor="pos-ki">Ki</label>
            <input
              id="pos-ki"
              type="text"
              inputMode="decimal"
              value={posKiDraft}
              disabled={disabled}
              onChange={(e) => setPosKiDraft(e.target.value)}
            />
          </div>
          <div className="field">
            <label htmlFor="pos-kd">Kd</label>
            <input
              id="pos-kd"
              type="text"
              inputMode="decimal"
              value={posKdDraft}
              disabled={disabled}
              onChange={(e) => setPosKdDraft(e.target.value)}
            />
          </div>
          <button
            type="button"
            className="btn-primary"
            disabled={disabled}
            style={{ gridColumn: "1 / -1" }}
            onClick={() => {
              const kp = parseFloatLocal(posKpDraft);
              const ki = parseFloatLocal(posKiDraft);
              const kd = parseFloatLocal(posKdDraft);
              if (kp !== null && ki !== null && kd !== null) {
                void run(() => onApplyPosPid(kp, ki, kd));
              }
            }}
          >
            写入位置环 PID
          </button>
        </div>
      </div>

      <div className="control-setpoints-hd">设定值（float 小端 → u32 寄存器）</div>
      <div className="control-setpoints-grid">
        <div className="field">
          <label htmlFor="iqref">Iq (A)</label>
          <input
            id="iqref"
            type="text"
            inputMode="decimal"
            value={iqDraft}
            disabled={disabled}
            onChange={(e) => setIqDraft(e.target.value)}
          />
        </div>
        <button
          type="button"
          className="btn-ghost"
          disabled={disabled}
          onClick={() => {
            const v = parseFloatLocal(iqDraft);
            if (v !== null) {
              void run(() => onApplyFloatReg(REG_IQ_REF, "REG_IQ_REF", v));
            }
          }}
        >
          写入
        </button>

        <div className="field">
          <label htmlFor="idref">Id (A)</label>
          <input
            id="idref"
            type="text"
            inputMode="decimal"
            value={idDraft}
            disabled={disabled}
            onChange={(e) => setIdDraft(e.target.value)}
          />
        </div>
        <button
          type="button"
          className="btn-ghost"
          disabled={disabled}
          onClick={() => {
            const v = parseFloatLocal(idDraft);
            if (v !== null) {
              void run(() => onApplyFloatReg(REG_ID_REF, "REG_ID_REF", v));
            }
          }}
        >
          写入
        </button>

        <div className="field">
          <label htmlFor="velref">速度给定</label>
          <input
            id="velref"
            type="text"
            inputMode="decimal"
            value={velDraft}
            disabled={disabled}
            onChange={(e) => setVelDraft(e.target.value)}
            title="单位与固件一致（如 rad/s 或 rpm，以 FOC 实现为准）"
          />
        </div>
        <button
          type="button"
          className="btn-ghost"
          disabled={disabled}
          onClick={() => {
            const v = parseFloatLocal(velDraft);
            if (v !== null) {
              void run(() => onApplyFloatReg(REG_VEL_REF, "REG_VEL_REF", v));
            }
          }}
        >
          写入
        </button>

        <div className="field">
          <label htmlFor="posref">位置给定</label>
          <input
            id="posref"
            type="text"
            inputMode="decimal"
            value={posDraft}
            disabled={disabled}
            onChange={(e) => setPosDraft(e.target.value)}
            title="单位与固件一致（如 rad 或圈数）"
          />
        </div>
        <button
          type="button"
          className="btn-ghost"
          disabled={disabled}
          onClick={() => {
            const v = parseFloatLocal(posDraft);
            if (v !== null) {
              void run(() => onApplyFloatReg(REG_POS_REF, "REG_POS_REF", v));
            }
          }}
        >
          写入
        </button>
      </div>
    </section>
  );
}

export const ControlPanel = memo(ControlPanelInner);
