import {
  useCallback,
  useEffect,
  useMemo,
  useRef,
  useState,
  startTransition,
  type ReactElement,
} from "react";
import "./App.css";
import type { ChartRow, ChartRowNorm } from "./chartTypes";
import { ControlPanel } from "./components/ControlPanel";
import { EventLog } from "./components/EventLog";
import { MonitorPanel } from "./components/MonitorPanel";
import { appendLog } from "./logStore";
import { BxiSerialLink, ProtocolError } from "./protocol/bxiLink";
import {
  buildFwAbort,
  buildFwCommit,
  buildFwData,
  buildFwStart,
  buildGetStatus,
  buildPing,
  buildRegRead,
  buildRegWrite,
  CMD_FW_ABORT,
  CMD_FW_COMMIT,
  CMD_FW_DATA,
  CMD_FW_START,
  CMD_GET_STATUS,
  CMD_PING,
  CMD_REG_READ,
  CMD_REG_WRITE,
  crc32Ieee,
} from "./protocol/bxiFrame";
import { decodeRegReadPayload } from "./protocol/regCodec";
import {
  BOOT_IAP_REG_ARM_KEY,
  CW_BIT_FAULT_RESET,
  OP_MODE_IDLE,
  REG_CONTROL_WORD,
  REG_DEVICE_ID,
  REG_IQ_MEAS,
  REG_OP_MODE,
  REG_PID_POS_KP,
  REG_PID_SPEED_KP,
  REG_SYS_BOOTLOADER_REQ,
  SW_BIT_ENABLED,
  SW_BIT_FAULT,
  SW_BIT_READY,
  SW_BIT_VOLTAGE_OK,
} from "./protocol/registers";

const MAX_CHART_POINTS = 160;
const CHUNK_DEFAULT = 128;

function formatHexU32(n: number): string {
  return "0x" + (n >>> 0).toString(16).toUpperCase().padStart(8, "0");
}

function floatToU32LE(x: number): number {
  const b = new ArrayBuffer(4);
  new DataView(b).setFloat32(0, x, true);
  return new DataView(b).getUint32(0, true);
}

function u32ToFloatLE(u: number): number {
  const b = new ArrayBuffer(4);
  new DataView(b).setUint32(0, u >>> 0, true);
  return new DataView(b).getFloat32(0, true);
}

const defaultPidLive = {
  speedKp: 0,
  speedKi: 0,
  speedKd: 0,
  posKp: 0,
  posKi: 0,
  posKd: 0,
};

function normalizeChartRows(chartData: ChartRow[]): ChartRowNorm[] {
  if (chartData.length === 0) {
    return [];
  }
  const t0 = chartData[0].t;
  return chartData.map((row, i) => ({
    ...row,
    x: i > 0 ? +(row.t - t0).toFixed(2) : 0,
  }));
}

export function App(): ReactElement {
  const linkRef = useRef<BxiSerialLink | null>(null);
  if (linkRef.current === null) {
    linkRef.current = new BxiSerialLink();
  }
  const monitorTimerRef = useRef<ReturnType<typeof setInterval> | null>(null);

  const [supported, setSupported] = useState(true);
  const [connected, setConnected] = useState(false);
  const [baud, setBaud] = useState(1_000_000);

  const [monitorOn, setMonitorOn] = useState(false);
  const [intervalMs, setIntervalMs] = useState(100);
  const [chartData, setChartData] = useState<ChartRow[]>([]);
  const [live, setLive] = useState({
    uptime: 0,
    opMode: 0,
    controlWord: 0,
    statusWord: 0,
    protoVer: 0,
    pid: defaultPidLive,
  });

  const [fwProgress, setFwProgress] = useState(0);
  const [fwBusy, setFwBusy] = useState(false);
  const [blReqBusy, setBlReqBusy] = useState(false);

  const chartDataNorm = useMemo(() => normalizeChartRows(chartData), [chartData]);

  const swBits = useMemo(() => {
    const sw = live.statusWord;
    return [
      sw & SW_BIT_READY ? "READY" : null,
      sw & SW_BIT_ENABLED ? "ENABLED" : null,
      sw & SW_BIT_FAULT ? "FAULT" : null,
      sw & SW_BIT_VOLTAGE_OK ? "VBUS_OK" : null,
    ]
      .filter(Boolean)
      .join(" · ");
  }, [live.statusWord]);

  useEffect(() => {
    setSupported(typeof navigator !== "undefined" && !!navigator.serial);
  }, []);

  const connect = useCallback(async () => {
    const link = linkRef.current!;
    try {
      if (!link.isWebSerialSupported()) {
        appendLog("不支持 Web Serial：请使用 Chrome / Edge，并确保为 https 或 localhost");
        return;
      }
      const port = await link.requestPort();
      await link.open(port, baud);
      setConnected(true);
      appendLog(`已连接，波特率 ${baud}`);
      try {
        const pong = await link.expectOk(CMD_PING, buildPing(), 1500);
        appendLog(`PING 应答: ${new TextDecoder().decode(pong)}`);
      } catch (e) {
        appendLog(`PING 跳过或失败: ${e instanceof Error ? e.message : String(e)}`);
      }
      try {
        const pl = await link.expectOk(CMD_REG_READ, buildRegRead(REG_DEVICE_ID, 4), 1500);
        const d = decodeRegReadPayload(pl);
        startTransition(() => {
          setLive((s) => ({
            ...s,
            protoVer: d.u32[1] ?? 0,
            uptime: d.u32[2] ?? 0,
          }));
        });
      } catch {
        /* 连接后读系统寄存器失败时不阻断 */
      }
    } catch (e) {
      appendLog(`连接失败: ${e instanceof Error ? e.message : String(e)}`);
      setConnected(false);
    }
  }, [baud]);

  const disconnect = useCallback(async () => {
    const link = linkRef.current!;
    setMonitorOn(false);
    try {
      await link.close();
    } catch {
      /* ignore */
    }
    setConnected(false);
    appendLog("已断开");
  }, []);

  /**
   * @brief 三次寄存器读仍需串行（单链路事务互斥）；首包合并 0x0000×4 减少一次「仅读 uptime」的往返。
   */
  const runMonitorTick = useCallback(async () => {
    const link = linkRef.current!;
    if (!link.connected) {
      return;
    }
    try {
      const plSys = await link.expectOk(CMD_REG_READ, buildRegRead(REG_DEVICE_ID, 4), 800);
      const decSys = decodeRegReadPayload(plSys);
      const protoVer = decSys.u32[1] ?? 0;
      const uptime = decSys.u32[2] ?? 0;

      const plM = await link.expectOk(CMD_REG_READ, buildRegRead(REG_OP_MODE, 3), 800);
      const decM = decodeRegReadPayload(plM);
      const opMode = decM.u32[0] ?? 0;
      const controlWord = decM.u32[1] ?? 0;
      const statusWord = decM.u32[2] ?? 0;

      const plF = await link.expectOk(CMD_REG_READ, buildRegRead(REG_IQ_MEAS, 5), 800);
      const decF = decodeRegReadPayload(plF);
      const iq = decF.f32[0] ?? 0;
      const vel = decF.f32[2] ?? 0;
      const pos = decF.f32[3] ?? 0;
      const elec = decF.f32[4] ?? 0;

      const t = performance.now() / 1000;
      startTransition(() => {
        setLive((s) => ({
          ...s,
          protoVer,
          uptime,
          opMode,
          controlWord,
          statusWord,
        }));
        setChartData((prev) => {
          const next = [...prev, { t, iq, vel, pos, elec }];
          return next.length > MAX_CHART_POINTS ? next.slice(-MAX_CHART_POINTS) : next;
        });
      });
    } catch (e) {
      appendLog(`监测读寄存器失败: ${e instanceof Error ? e.message : String(e)}`);
    }
  }, []);

  useEffect(() => {
    if (!connected || !monitorOn) {
      if (monitorTimerRef.current) {
        clearInterval(monitorTimerRef.current);
        monitorTimerRef.current = null;
      }
      return;
    }
    void runMonitorTick();
    monitorTimerRef.current = setInterval(() => void runMonitorTick(), intervalMs);
    return () => {
      if (monitorTimerRef.current) {
        clearInterval(monitorTimerRef.current);
        monitorTimerRef.current = null;
      }
    };
  }, [connected, monitorOn, intervalMs, runMonitorTick]);

  const refreshControlRegisters = useCallback(async () => {
    const link = linkRef.current!;
    if (!link.connected) {
      return;
    }
    const pl = await link.expectOk(CMD_REG_READ, buildRegRead(REG_OP_MODE, 3), 2000);
    const d = decodeRegReadPayload(pl);
    let pid = defaultPidLive;
    try {
      const plPid = await link.expectOk(CMD_REG_READ, buildRegRead(REG_PID_SPEED_KP, 6), 2000);
      const dp = decodeRegReadPayload(plPid);
      const u = dp.u32;
      pid = {
        speedKp: u32ToFloatLE(u[0] ?? 0),
        speedKi: u32ToFloatLE(u[1] ?? 0),
        speedKd: u32ToFloatLE(u[2] ?? 0),
        posKp: u32ToFloatLE(u[3] ?? 0),
        posKi: u32ToFloatLE(u[4] ?? 0),
        posKd: u32ToFloatLE(u[5] ?? 0),
      };
    } catch {
      /* 无 PID 寄存器的旧固件 */
    }
    startTransition(() => {
      setLive((s) => ({
        ...s,
        opMode: d.u32[0] ?? 0,
        controlWord: d.u32[1] ?? 0,
        statusWord: d.u32[2] ?? 0,
        pid,
      }));
    });
  }, []);

  const onApplyOpMode = useCallback(async (mode: number) => {
    const link = linkRef.current!;
    await link.expectOk(CMD_REG_WRITE, buildRegWrite(REG_OP_MODE, [mode >>> 0]), 2000);
    appendLog(`已写入 OP_MODE=${mode}`);
  }, []);

  const onApplyControlWord = useCallback(async (cw: number) => {
    const link = linkRef.current!;
    await link.expectOk(CMD_REG_WRITE, buildRegWrite(REG_CONTROL_WORD, [cw >>> 0]), 2000);
    appendLog(`已写入 ControlWord=${formatHexU32(cw)}`);
  }, []);

  const onQuickIdle = useCallback(async () => {
    const link = linkRef.current!;
    await link.expectOk(CMD_REG_WRITE, buildRegWrite(REG_OP_MODE, [OP_MODE_IDLE]), 2000);
    await link.expectOk(CMD_REG_WRITE, buildRegWrite(REG_CONTROL_WORD, [0]), 2000);
    appendLog("已置 OP_MODE=IDLE 且 ControlWord=0");
  }, []);

  const onFaultReset = useCallback(async () => {
    const link = linkRef.current!;
    const pl = await link.expectOk(CMD_REG_READ, buildRegRead(REG_OP_MODE, 3), 2000);
    const d = decodeRegReadPayload(pl);
    const base = d.u32[1] ?? 0;
    const cw = base | CW_BIT_FAULT_RESET;
    await link.expectOk(CMD_REG_WRITE, buildRegWrite(REG_CONTROL_WORD, [cw]), 2000);
    appendLog("已发送故障复位（ControlWord | FAULT_RESET）");
  }, []);

  const onApplyFloatReg = useCallback(async (reg: number, name: string, value: number) => {
    const link = linkRef.current!;
    const u = floatToU32LE(value);
    await link.expectOk(CMD_REG_WRITE, buildRegWrite(reg, [u]), 2000);
    appendLog(`已写入 ${name}=${value}（u32 ${formatHexU32(u)}）`);
  }, []);

  const onApplySpeedPid = useCallback(async (kp: number, ki: number, kd: number) => {
    const link = linkRef.current!;
    await link.expectOk(
      CMD_REG_WRITE,
      buildRegWrite(REG_PID_SPEED_KP, [floatToU32LE(kp), floatToU32LE(ki), floatToU32LE(kd)]),
      2500,
    );
    appendLog(`已写入速度环 PID: Kp=${kp} Ki=${ki} Kd=${kd}`);
  }, []);

  const onApplyPosPid = useCallback(async (kp: number, ki: number, kd: number) => {
    const link = linkRef.current!;
    await link.expectOk(
      CMD_REG_WRITE,
      buildRegWrite(REG_PID_POS_KP, [floatToU32LE(kp), floatToU32LE(ki), floatToU32LE(kd)]),
      2500,
    );
    appendLog(`已写入位置环 PID: Kp=${kp} Ki=${ki} Kd=${kd}`);
  }, []);

  const onGetStatus = useCallback(async () => {
    const link = linkRef.current!;
    if (!link.connected) {
      return;
    }
    try {
      const pl = await link.expectOk(CMD_GET_STATUS, buildGetStatus(), 1500);
      appendLog(
        `GET_STATUS len=${pl.length} hex=${Array.from(pl)
          .map((b) => b.toString(16).padStart(2, "0"))
          .join(" ")}`,
      );
    } catch (e) {
      appendLog(`GET_STATUS 失败: ${e instanceof Error ? e.message : String(e)}`);
    }
  }, []);

  const onRequestBootloader = useCallback(async () => {
    const link = linkRef.current!;
    if (!link.connected) {
      return;
    }
    setBlReqBusy(true);
    try {
      await link.expectOk(
        CMD_REG_WRITE,
        buildRegWrite(REG_SYS_BOOTLOADER_REQ, [BOOT_IAP_REG_ARM_KEY]),
        2500,
      );
      appendLog("已请求进入 Bootloader（REG 0x0004），设备将复位；请重新选择串口连接后再烧录。");
      try {
        await link.close();
      } catch {
        /* ignore */
      }
      setConnected(false);
    } catch (e) {
      appendLog(`请求 Bootloader 失败: ${e instanceof Error ? e.message : String(e)}`);
      if (e instanceof ProtocolError && e.errCode !== undefined) {
        appendLog(`协议错误码: 0x${e.errCode.toString(16)}（若为模式错误，请将 OP_MODE 置为 IDLE/OFF/FAULT）`);
      }
    } finally {
      setBlReqBusy(false);
    }
  }, []);

  const onFirmwarePick = useCallback(async (file: File | null) => {
    const link = linkRef.current!;
    if (!file || !link.connected) {
      return;
    }
    const buf = new Uint8Array(await file.arrayBuffer());
    if (buf.length === 0) {
      appendLog("固件文件为空");
      return;
    }
    const crc = crc32Ieee(buf);
    setFwBusy(true);
    startTransition(() => setFwProgress(0));
    appendLog(`开始 IAP：${file.name}，${buf.length} 字节，CRC32=${formatHexU32(crc)}`);
    try {
      await link.expectOk(CMD_FW_START, buildFwStart(buf.length, crc), 5000);
      appendLog("FW_START 已确认");
      const chunkSz = CHUNK_DEFAULT;
      let seq = 0;
      for (let off = 0; off < buf.length; off += chunkSz) {
        const chunk = buf.subarray(off, off + chunkSz);
        await link.expectOk(CMD_FW_DATA, buildFwData(seq, chunk), 3000);
        seq += 1;
        const pct = Math.round(((off + chunk.length) / buf.length) * 90);
        startTransition(() => setFwProgress(pct));
      }
      startTransition(() => setFwProgress(92));
      try {
        const pl = await link.expectOk(CMD_FW_COMMIT, buildFwCommit(), 5000);
        appendLog(
          `FW_COMMIT 成功，应答: ${Array.from(pl)
            .map((b) => b.toString(16).padStart(2, "0"))
            .join(" ")}`,
        );
      } catch (ce) {
        if (ce instanceof Error && /超时|closed|断开/i.test(ce.message)) {
          appendLog("FW_COMMIT 后串口断开或超时（Bootloader 可能已复位），若电源与接线正常可重新连接验证。");
        } else {
          throw ce;
        }
      }
      startTransition(() => setFwProgress(100));
    } catch (e) {
      const msg = e instanceof Error ? e.message : String(e);
      appendLog(`IAP 失败: ${msg}`);
      if (e instanceof ProtocolError && e.errCode !== undefined) {
        appendLog(`协议错误码: 0x${e.errCode.toString(16)}`);
      }
      try {
        await link.expectOk(CMD_FW_ABORT, buildFwAbort(), 1500);
      } catch {
        /* ignore */
      }
    } finally {
      setFwBusy(false);
    }
  }, []);

  const onToggleMonitor = useCallback(() => {
    setMonitorOn((v) => !v);
  }, []);

  const onIntervalMsChange = useCallback((ms: number) => {
    setIntervalMs(ms);
  }, []);

  const onClearChart = useCallback(() => {
    setChartData([]);
  }, []);

  return (
    <div className="app-shell">
      <header className="app-header">
        <div>
          <h1 className="app-title">BXI Hand Motor</h1>
          <p className="app-sub">
            通过 USB 转 RS485（虚拟串口）与驱动板通讯。请在 <strong>Chrome / Edge</strong> 中打开本页（Windows / Linux
            均支持 Web Serial）。生产环境请使用 <strong>HTTPS</strong> 或 <strong>localhost</strong>。
          </p>
        </div>
        <span className={connected ? "badge" : "badge off"}>
          <span className="dot" />
          {connected ? "已连接" : "未连接"}
        </span>
      </header>

      {!supported ? (
        <div className="card" style={{ marginBottom: "1rem", borderColor: "rgba(240,113,120,0.4)" }}>
          <p style={{ margin: 0, color: "var(--danger)" }}>
            当前浏览器不支持 Web Serial，请换用 Chromium 内核浏览器，并确保页面运行在安全上下文中。
          </p>
        </div>
      ) : null}

      <div className="grid">
        <section className="card">
          <h2>串口连接</h2>
          <div className="row">
            <div className="field">
              <label htmlFor="baud">波特率</label>
              <select
                id="baud"
                value={baud}
                disabled={connected}
                onChange={(e) => setBaud(Number(e.target.value))}
              >
                {[9600, 115200, 230400, 460800, 921600, 1000000].map((b) => (
                  <option key={b} value={b}>
                    {b}
                  </option>
                ))}
              </select>
            </div>
          </div>
          <div className="row" style={{ marginTop: "0.85rem" }}>
            {!connected ? (
              <button type="button" className="btn-primary" disabled={!supported} onClick={() => void connect()}>
                选择设备并连接
              </button>
            ) : (
              <button type="button" className="btn-danger" onClick={() => void disconnect()}>
                断开
              </button>
            )}
            <button type="button" className="btn-ghost" disabled={!connected} onClick={() => void onGetStatus()}>
              读取状态帧
            </button>
          </div>
          <p className="hint">连接时会弹出系统串口选择窗口，请选择 USB‑485 转换器对应的 COM / ttyUSB 端口。</p>
        </section>

        <section className="card">
          <h2>固件烧录（IAP）</h2>
          <p className="hint" style={{ marginTop: 0 }}>
            若设备已在 <strong>Bootloader</strong>，可直接选 bin 烧录。若正跑<strong>应用</strong>，请先点下方「请求进入
            Bootloader」（须在 IDLE / OFF / FAULT），设备复位后<strong>重新连接串口</strong>再烧录。协议与{" "}
            <code>host_pc/iap_upload.py</code> 一致；命令行可使用 <code>--from-app</code>。
          </p>
          <div className="row" style={{ marginTop: "0.5rem", flexWrap: "wrap", gap: "0.5rem" }}>
            <button
              type="button"
              className="btn-ghost"
              disabled={!connected || fwBusy || blReqBusy}
              onClick={() => void onRequestBootloader()}
            >
              {blReqBusy ? "发送中…" : "请求进入 Bootloader"}
            </button>
          </div>
          <label className="btn-ghost" style={{ display: "inline-block", marginTop: "0.5rem" }}>
            <input
              type="file"
              accept=".bin,application/octet-stream"
              disabled={!connected || fwBusy}
              style={{ display: "none" }}
              onChange={(e) => void onFirmwarePick(e.target.files?.[0] ?? null)}
            />
            选择 .bin 并开始烧录
          </label>
          <div className="progress-outer" aria-hidden>
            <div className="progress-inner" style={{ width: `${fwProgress}%` }} />
          </div>
        </section>
      </div>

      <ControlPanel
        connected={connected}
        opMode={live.opMode}
        controlWord={live.controlWord}
        pidSnapshot={live.pid}
        onApplyOpMode={onApplyOpMode}
        onApplyControlWord={onApplyControlWord}
        onQuickIdle={onQuickIdle}
        onFaultReset={onFaultReset}
        onRefresh={refreshControlRegisters}
        onApplyFloatReg={onApplyFloatReg}
        onApplySpeedPid={onApplySpeedPid}
        onApplyPosPid={onApplyPosPid}
      />

      <MonitorPanel
        connected={connected}
        monitorOn={monitorOn}
        intervalMs={intervalMs}
        chartDataNorm={chartDataNorm}
        live={live}
        swBits={swBits}
        onToggleMonitor={onToggleMonitor}
        onIntervalMsChange={onIntervalMsChange}
        onClearChart={onClearChart}
      />

      <EventLog />
    </div>
  );
}
