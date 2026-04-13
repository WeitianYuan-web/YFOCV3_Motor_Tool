/**
 * @file bxiLink.ts
 * @brief Web Serial 链路：发送请求并等待对应应答帧
 */

import {
  FrameParser,
  isResponseTo,
  CMD_RSP_OK_MASK,
  CMD_RSP_ERR_MASK,
} from "./bxiFrame";

export type FrameHandler = (cmd: number, payload: Uint8Array) => void;

export class ProtocolError extends Error {
  constructor(
    message: string,
    readonly errCode?: number,
  ) {
    super(message);
    this.name = "ProtocolError";
  }
}

function okRsp(cmd: number): boolean {
  return (cmd & CMD_RSP_ERR_MASK) === CMD_RSP_OK_MASK;
}

function errRsp(cmd: number): boolean {
  return (cmd & CMD_RSP_ERR_MASK) === CMD_RSP_ERR_MASK;
}

type PendingSlot = {
  req: number;
  resolve: (v: { cmd: number; payload: Uint8Array }) => void;
  reject: (e: Error) => void;
  timer: ReturnType<typeof setTimeout>;
};

export class BxiSerialLink {
  private port: SerialPort | null = null;
  private parser = new FrameParser();
  private readLoopAbort = false;
  private readPromise: Promise<void> | null = null;

  private pending: PendingSlot | undefined;

  private lockChain: Promise<void> = Promise.resolve();

  onUnsolicited: FrameHandler | undefined;

  get connected(): boolean {
    return this.port !== null;
  }

  isWebSerialSupported(): boolean {
    return typeof navigator !== "undefined" && !!navigator.serial;
  }

  async requestPort(): Promise<SerialPort> {
    if (!navigator.serial) {
      throw new Error("当前浏览器不支持 Web Serial（请使用 Chrome / Edge，且为 HTTPS 或 localhost）");
    }
    return navigator.serial.requestPort();
  }

  async open(port: SerialPort, baudRate: number): Promise<void> {
    if (this.port) {
      await this.close();
    }
    await port.open({ baudRate });
    this.port = port;
    this.parser = new FrameParser();
    this.readLoopAbort = false;
    this.readPromise = this.runReadLoop();
  }

  async close(): Promise<void> {
    this.readLoopAbort = true;
    if (this.pending) {
      clearTimeout(this.pending.timer);
      this.pending.reject(new Error("串口已关闭"));
      this.pending = undefined;
    }
    await this.readPromise?.catch(() => {});
    this.readPromise = null;
    if (this.port) {
      try {
        await this.port.close();
      } catch {
        /* ignore */
      }
      this.port = null;
    }
  }

  private onParsedFrame(cmd: number, payload: Uint8Array): void {
    if (this.pending && isResponseTo(this.pending.req, cmd)) {
      clearTimeout(this.pending.timer);
      const p = this.pending;
      this.pending = undefined;
      p.resolve({ cmd, payload });
      return;
    }
    this.onUnsolicited?.(cmd, payload);
  }

  private async runReadLoop(): Promise<void> {
    const port = this.port;
    if (!port?.readable) {
      return;
    }
    const reader = port.readable.getReader();
    try {
      while (!this.readLoopAbort) {
        const { value, done } = await reader.read();
        if (done) {
          break;
        }
        if (!value) {
          continue;
        }
        for (let i = 0; i < value.length; i++) {
          const r = this.parser.feed(value[i]);
          if (r) {
            this.onParsedFrame(r.cmd, r.payload);
          }
        }
      }
    } finally {
      reader.releaseLock();
    }
  }

  private withLock<T>(fn: () => Promise<T>): Promise<T> {
    const next = this.lockChain.then(fn, fn);
    this.lockChain = next.then(
      () => {},
      () => {},
    );
    return next;
  }

  async sendRaw(frame: Uint8Array): Promise<void> {
    const port = this.port;
    if (!port?.writable) {
      throw new Error("串口未连接");
    }
    const w = port.writable.getWriter();
    try {
      await w.write(frame);
    } finally {
      w.releaseLock();
    }
  }

  /**
   * @brief 发送请求帧并等待匹配应答（成功或失败码）
   */
  async transact(reqCmd: number, frame: Uint8Array, timeoutMs = 2000): Promise<{ cmd: number; payload: Uint8Array }> {
    return this.withLock(async () => {
      if (this.pending) {
        throw new Error("内部状态异常：已有未完成事务");
      }
      const port = this.port;
      if (!port?.writable) {
        throw new Error("串口未连接");
      }

      const p = new Promise<{ cmd: number; payload: Uint8Array }>((resolve, reject) => {
        const slot: PendingSlot = {
          req: reqCmd,
          resolve,
          reject,
          timer: setTimeout(() => {
            if (this.pending === slot) {
              this.pending = undefined;
              reject(new Error(`应答超时（${timeoutMs} ms），命令 0x${reqCmd.toString(16)}`));
            }
          }, timeoutMs),
        };
        this.pending = slot;
      });

      const w = port.writable.getWriter();
      try {
        await w.write(frame);
      } finally {
        w.releaseLock();
      }

      return p;
    });
  }

  async expectOk(reqCmd: number, frame: Uint8Array, timeoutMs = 2000): Promise<Uint8Array> {
    const { cmd, payload } = await this.transact(reqCmd, frame, timeoutMs);
    if (okRsp(cmd)) {
      return payload;
    }
    if (errRsp(cmd) && payload.length >= 1) {
      throw new ProtocolError(`设备返回错误码 0x${payload[0].toString(16)}`, payload[0]);
    }
    throw new ProtocolError(`未知应答 0x${cmd.toString(16)}`);
  }
}

/** 重新导出 build 函数，便于 UI 层 import */
export * as bxiFrame from "./bxiFrame";
