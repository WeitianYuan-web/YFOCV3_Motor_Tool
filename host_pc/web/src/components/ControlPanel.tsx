/**
 * @file ControlPanel.tsx
 * @brief 驱动控制：模式 / ControlWord / 电流·速度·位置给定 + PID（与 protocol_reg 一致）
 *
 * @note  写入前根据固件 MODE_MASK 检测当前模式，不满足时显示警告提示；
 *        PID 读回值使用 float32 精度显示（toPrecision(7)），修复 0.1→0.10000000149 的问题。
 */

import {
  memo,
  useCallback,
  useEffect,
  useState,
  type ChangeEvent,
  type ReactElement,
} from "react";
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

/* =========================================================================
 * 工具函数
 * =========================================================================*/

/**
 * @brief 将 float64 JS 数格式化为 float32 有效精度（7 位有效数字）并去除多余零。
 *
 * @details 固件 REG 存储为 float32（IEEE-754 单精度），读回后转 float64 会引入
 *          精度误差（如 0.1 → 0.10000000149011612）。toPrecision(7) 四舍五入至
 *          float32 实际精度范围，再 parseFloat 去掉末尾无效零，得到干净字符串 "0.1"。
 */
function formatF32Display(v: number): string {
  if (!Number.isFinite(v) || v === 0) return "0";
  return parseFloat(v.toPrecision(7)).toString();
}

/** @brief 解析用户输入的浮点数，支持逗号作为小数点 */
function parseFloatLocal(s: string): number | null {
  const v = Number.parseFloat(s.replace(",", "."));
  return Number.isFinite(v) ? v : null;
}

/* =========================================================================
 * 模式写入合法性（与 protocol_reg.h MODE_MASK_* 对齐）
 * =========================================================================*/

/**
 * @brief 各寄存器允许写入的 OP_MODE 集合（来自固件 MODE_MASK_*）
 *
 * MODE_MASK_CLOSED_LOOP = TORQUE(5)|SPEED(6)|POSITION(7)
 * IQ/ID：CLOSED_LOOP | VOLTAGE_OPEN(8)
 * VEL   ：CLOSED_LOOP
 * POS   ：POSITION(7) only
 * PID   ：MODE_MASK_PID_TUNING = SAFE(0,1,2)|CALIB(2,3,4)|CLOSED_LOOP(5,6,7)
 */
const IQ_ID_ALLOWED = new Set([5, 6, 7, 8]);
const VEL_ALLOWED   = new Set([5, 6, 7]);
const POS_ALLOWED   = new Set([7]);
const PID_ALLOWED   = new Set([0, 1, 2, 3, 4, 5, 6, 7]); /* 不含 VOLTAGE_OPEN=8 */

function modeWarn(allowed: Set<number>, cur: number, desc: string): string | null {
  if (allowed.has(cur)) return null;
  const name = OP_MODE_NAMES[cur] ?? `MODE_${cur}`;
  return `⚠ 当前 ${name}，${desc}`;
}

/* =========================================================================
 * 组件类型
 * =========================================================================*/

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
  onApplyOpMode: (mode: number) => Promise<void>;
  onApplyControlWord: (cw: number) => Promise<void>;
  onQuickIdle: () => Promise<void>;
  onFaultReset: () => Promise<void>;
  onRefresh: () => Promise<void>;
  onApplyFloatReg: (reg: number, name: string, value: number) => Promise<void>;
  onApplySpeedPid: (kp: number, ki: number, kd: number) => Promise<void>;
  onApplyPosPid: (kp: number, ki: number, kd: number) => Promise<void>;
};

/* =========================================================================
 * 子组件：单行警告文本
 * =========================================================================*/
function WarnText({ text }: { text: string | null }): ReactElement | null {
  if (!text) return null;
  return <p className="mode-warn-text">{text}</p>;
}

/* =========================================================================
 * 模式选项
 * =========================================================================*/
function opModeOptions(): { value: number; label: string }[] {
  return Object.entries(OP_MODE_NAMES)
    .map(([k, label]) => ({ value: Number(k), label }))
    .sort((a, b) => a.value - b.value);
}

/* =========================================================================
 * 主组件
 * =========================================================================*/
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

  /* PID 草稿：字符串形式，保留用户正在输入的内容 */
  const [spdKpDraft, setSpdKpDraft] = useState("0");
  const [spdKiDraft, setSpdKiDraft] = useState("0");
  const [spdKdDraft, setSpdKdDraft] = useState("0");
  const [posKpDraft, setPosKpDraft] = useState("0");
  const [posKiDraft, setPosKiDraft] = useState("0");
  const [posKdDraft, setPosKdDraft] = useState("0");

  /* 设定值草稿 */
  const [iqDraft, setIqDraft] = useState("0");
  const [idDraft, setIdDraft] = useState("0");
  const [velDraft, setVelDraft] = useState("0");
  const [posDraft, setPosDraft] = useState("0");

  const [busy, setBusy] = useState(false);

  /* 同步从设备刷新过来的 OP_MODE */
  useEffect(() => { setOpDraft(opMode); }, [opMode]);
  /* 同步 ControlWord */
  useEffect(() => { setCwDraft(controlWord); }, [controlWord]);

  /**
   * @brief 同步 PID 快照到输入草稿：使用 float32 精度格式化，避免 0.10000000149 显示问题。
   */
  useEffect(() => {
    const p = pidSnapshot;
    setSpdKpDraft(formatF32Display(p.speedKp));
    setSpdKiDraft(formatF32Display(p.speedKi));
    setSpdKdDraft(formatF32Display(p.speedKd));
    setPosKpDraft(formatF32Display(p.posKp));
    setPosKiDraft(formatF32Display(p.posKi));
    setPosKdDraft(formatF32Display(p.posKd));
  }, [
    pidSnapshot.speedKp,
    pidSnapshot.speedKi,
    pidSnapshot.speedKd,
    pidSnapshot.posKp,
    pidSnapshot.posKi,
    pidSnapshot.posKd,
  ]);

  /* 包装异步操作：统一 busy 状态 + 错误日志 */
  const run = useCallback(
    async (fn: () => Promise<void>) => {
      if (!connected) return;
      setBusy(true);
      try {
        await fn();
        await onRefresh();
      } catch (e) {
        const msg = e instanceof Error ? e.message : String(e);
        appendLog(`控制命令失败: ${msg}`);
        if (e instanceof ProtocolError && e.errCode !== undefined) {
          appendLog(
            `协议错误码: 0x${e.errCode.toString(16)}（0x10=ACCESS 0x11=MODE 0x12=RANGE 0x14=FAULT_ACTIVE）`,
          );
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

  const disabled = !connected || busy;

  /* 模式写入合法性警告（基于当前 opMode） */
  const iqWarn  = modeWarn(IQ_ID_ALLOWED, opMode, "需 TORQUE/SPEED/POSITION/VOLTAGE_OPEN 才可写");
  const velWarn = modeWarn(VEL_ALLOWED,   opMode, "需 TORQUE/SPEED/POSITION 才可写");
  const posWarn = modeWarn(POS_ALLOWED,   opMode, "仅 POSITION 模式可写");
  const pidWarn = modeWarn(PID_ALLOWED,   opMode, "VOLTAGE_OPEN 模式下不可写 PID");

  return (
    <section className="card control-panel-card">
      <h2>运行控制</h2>
      <p className="hint" style={{ marginTop: 0 }}>
        通过 <code>REG_WRITE</code> 修改模式与控制量；写入受固件{" "}
        <strong>OP_MODE 与 mode mask</strong> 约束（例如 <code>POS_REF</code> 仅在位置模式可写，
        <code>VEL_REF</code> 在闭环速度/扭矩/位置等组合下可写）。
        与实时监测共用串口时自动排队。
      </p>

      {/* 快捷操作 */}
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

      {/* OP_MODE */}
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

      {/* ControlWord */}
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

      {/* ============================================================
          PID
          ============================================================ */}
      <div className="control-setpoints-hd" style={{ marginTop: "1.15rem" }}>
        PID（一次 REG_WRITE 连续 3 个 u32）
        {pidWarn && <span className="mode-warn-badge">{pidWarn}</span>}
      </div>

      {/* 速度环 PID */}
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
            title={pidWarn ?? undefined}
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

        {/* 位置环 PID */}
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
            title={pidWarn ?? undefined}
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

      {/* ============================================================
          设定值（float 小端 → u32 寄存器）
          ============================================================ */}
      <div className="control-setpoints-hd">设定值（float 小端 → u32 寄存器）</div>
      <div className="control-setpoints-grid">

        {/* Iq */}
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
          className={iqWarn ? "btn-ghost btn-mode-warn" : "btn-ghost"}
          disabled={disabled}
          title={iqWarn ?? undefined}
          onClick={() => {
            const v = parseFloatLocal(iqDraft);
            if (v !== null) void run(() => onApplyFloatReg(REG_IQ_REF, "REG_IQ_REF", v));
          }}
        >
          写入
        </button>
        <WarnText text={iqWarn} />

        {/* Id */}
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
          className={iqWarn ? "btn-ghost btn-mode-warn" : "btn-ghost"}
          disabled={disabled}
          title={iqWarn ?? undefined}
          onClick={() => {
            const v = parseFloatLocal(idDraft);
            if (v !== null) void run(() => onApplyFloatReg(REG_ID_REF, "REG_ID_REF", v));
          }}
        >
          写入
        </button>
        <WarnText text={iqWarn} />

        {/* 速度给定 */}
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
          className={velWarn ? "btn-ghost btn-mode-warn" : "btn-ghost"}
          disabled={disabled}
          title={velWarn ?? undefined}
          onClick={() => {
            const v = parseFloatLocal(velDraft);
            if (v !== null) void run(() => onApplyFloatReg(REG_VEL_REF, "REG_VEL_REF", v));
          }}
        >
          写入
        </button>
        <WarnText text={velWarn} />

        {/* 位置给定 */}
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
          className={posWarn ? "btn-ghost btn-mode-warn" : "btn-ghost"}
          disabled={disabled}
          title={posWarn ?? undefined}
          onClick={() => {
            const v = parseFloatLocal(posDraft);
            if (v !== null) void run(() => onApplyFloatReg(REG_POS_REF, "REG_POS_REF", v));
          }}
        >
          写入
        </button>
        <WarnText text={posWarn} />
      </div>
    </section>
  );
}

export const ControlPanel = memo(ControlPanelInner);
