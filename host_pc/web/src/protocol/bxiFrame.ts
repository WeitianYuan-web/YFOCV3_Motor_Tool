/**
 * @file bxiFrame.ts
 * @brief 与 host_pc/bx_frame.py、固件 transport 一致的帧编码与 CRC
 */

export const COMM_PROTO_VER = 0x02;
const TR_SOF0 = 0xa5;
const TR_SOF1 = 0x5a;

export const CMD_PING = 0x01;
export const CMD_GET_STATUS = 0x02;
export const CMD_FW_START = 0x20;
export const CMD_FW_DATA = 0x21;
export const CMD_FW_COMMIT = 0x22;
export const CMD_FW_ABORT = 0x23;
export const CMD_REG_READ = 0x30;
export const CMD_REG_WRITE = 0x31;
export const CMD_FAULT_CLEAR = 0x32;

export const CMD_RSP_OK_MASK = 0x80;
export const CMD_RSP_ERR_MASK = 0xc0;

export function crc16CcittBlock(data: Uint8Array): number {
  let crc = 0xffff;
  for (let i = 0; i < data.length; i++) {
    crc ^= data[i] << 8;
    for (let b = 0; b < 8; b++) {
      if (crc & 0x8000) {
        crc = ((crc << 1) ^ 0x1021) & 0xffff;
      } else {
        crc = (crc << 1) & 0xffff;
      }
    }
  }
  return crc;
}

export function buildFrame(cmd: number, payload: Uint8Array = new Uint8Array(0)): Uint8Array {
  if (payload.length > 512) {
    throw new Error("payload too large");
  }
  const body = new Uint8Array(4 + payload.length);
  body[0] = COMM_PROTO_VER;
  body[1] = cmd & 0xff;
  body[2] = payload.length & 0xff;
  body[3] = (payload.length >> 8) & 0xff;
  body.set(payload, 4);
  const c = crc16CcittBlock(body);
  const out = new Uint8Array(2 + body.length + 2);
  out[0] = TR_SOF0;
  out[1] = TR_SOF1;
  out.set(body, 2);
  out[out.length - 2] = c & 0xff;
  out[out.length - 1] = (c >> 8) & 0xff;
  return out;
}

export function buildRegRead(addr: number, count: number): Uint8Array {
  if (count < 1 || count > 127) {
    throw new Error("count out of range");
  }
  const pl = new Uint8Array(3);
  pl[0] = addr & 0xff;
  pl[1] = (addr >> 8) & 0xff;
  pl[2] = count & 0xff;
  return buildFrame(CMD_REG_READ, pl);
}

export function buildRegWrite(addr: number, values: number[]): Uint8Array {
  const count = values.length;
  if (count < 1 || count > 127) {
    throw new Error("count out of range");
  }
  const pl = new Uint8Array(3 + count * 4);
  pl[0] = addr & 0xff;
  pl[1] = (addr >> 8) & 0xff;
  pl[2] = count & 0xff;
  const dv = new DataView(pl.buffer, pl.byteOffset);
  for (let i = 0; i < count; i++) {
    dv.setUint32(3 + i * 4, values[i] >>> 0, true);
  }
  return buildFrame(CMD_REG_WRITE, pl);
}

export function buildPing(): Uint8Array {
  return buildFrame(CMD_PING);
}

export function buildGetStatus(): Uint8Array {
  return buildFrame(CMD_GET_STATUS);
}

/** @brief IEEE CRC32，与 Python zlib.crc32 / 固件 IAP 一致 */
export function crc32Ieee(data: Uint8Array): number {
  let c = 0xffffffff;
  for (let i = 0; i < data.length; i++) {
    c ^= data[i];
    for (let j = 0; j < 8; j++) {
      c = (c >>> 1) ^ (0xedb88320 & (0 - (c & 1)));
    }
  }
  return (~c) >>> 0;
}

export function buildFwStart(totalSize: number, imageCrc32: number): Uint8Array {
  const pl = new Uint8Array(8);
  const dv = new DataView(pl.buffer);
  dv.setUint32(0, totalSize >>> 0, true);
  dv.setUint32(4, imageCrc32 >>> 0, true);
  return buildFrame(CMD_FW_START, pl);
}

export function buildFwData(seq: number, chunk: Uint8Array): Uint8Array {
  if (chunk.length > 256) {
    throw new Error("chunk too large");
  }
  const pl = new Uint8Array(4 + chunk.length);
  const dv = new DataView(pl.buffer);
  dv.setUint16(0, seq & 0xffff, true);
  dv.setUint16(2, chunk.length & 0xffff, true);
  pl.set(chunk, 4);
  return buildFrame(CMD_FW_DATA, pl);
}

export function buildFwCommit(): Uint8Array {
  return buildFrame(CMD_FW_COMMIT);
}

export function buildFwAbort(): Uint8Array {
  return buildFrame(CMD_FW_ABORT);
}

type ParseResult = { cmd: number; payload: Uint8Array };

/**
 * @brief 逐字节解析，与 Python FrameParser 等价
 */
export class FrameParser {
  private st: "SOF0" | "SOF1" | "VER" | "CMD" | "LEN0" | "LEN1" | "PAY" | "CRC0" | "CRC1" = "SOF0";
  private ver = 0;
  private cmd = 0;
  private ln = 0;
  private pay: number[] = [];
  private crcLo = 0;

  feed(b: number): ParseResult | null {
    b &= 0xff;
    switch (this.st) {
      case "SOF0":
        this.st = b === TR_SOF0 ? "SOF1" : "SOF0";
        return null;
      case "SOF1":
        if (b === TR_SOF1) {
          this.st = "VER";
        } else if (b === TR_SOF0) {
          this.st = "SOF1";
        } else {
          this.st = "SOF0";
        }
        return null;
      case "VER":
        this.ver = b;
        if (this.ver !== COMM_PROTO_VER) {
          this.st = "SOF0";
          return null;
        }
        this.st = "CMD";
        return null;
      case "CMD":
        this.cmd = b;
        this.st = "LEN0";
        return null;
      case "LEN0":
        this.ln = b;
        this.st = "LEN1";
        return null;
      case "LEN1":
        this.ln |= b << 8;
        if (this.ln > 512) {
          this.st = "SOF0";
          return null;
        }
        this.pay = [];
        this.st = this.ln > 0 ? "PAY" : "CRC0";
        return null;
      case "PAY":
        this.pay.push(b);
        if (this.pay.length >= this.ln) {
          this.st = "CRC0";
        }
        return null;
      case "CRC0":
        this.crcLo = b;
        this.st = "CRC1";
        return null;
      case "CRC1": {
        const got = this.crcLo | (b << 8);
        const body = new Uint8Array(4 + this.pay.length);
        body[0] = this.ver;
        body[1] = this.cmd;
        body[2] = this.ln & 0xff;
        body[3] = (this.ln >> 8) & 0xff;
        for (let i = 0; i < this.pay.length; i++) {
          body[4 + i] = this.pay[i];
        }
        const exp = crc16CcittBlock(body);
        this.st = "SOF0";
        if (got !== exp) {
          return null;
        }
        return { cmd: this.cmd, payload: Uint8Array.from(this.pay) };
      }
      default:
        this.st = "SOF0";
        return null;
    }
  }
}

export function isResponseTo(reqCmd: number, rspCmd: number): boolean {
  return (rspCmd & 0x80) !== 0 && (rspCmd & 0x7f) === (reqCmd & 0x7f);
}

export function isOkResponse(rspCmd: number): boolean {
  return (rspCmd & CMD_RSP_ERR_MASK) === CMD_RSP_OK_MASK;
}
