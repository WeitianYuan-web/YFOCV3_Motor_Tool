/**
 * @file regCodec.ts
 * @brief 寄存器应答解析与 float 位型转换（小端 u32 ↔ IEEE754）
 */

export function decodeRegReadPayload(payload: Uint8Array): { addr: number; u32: number[]; f32: number[] } {
  if (payload.length < 2) {
    throw new Error("寄存器应答过短");
  }
  const addr = payload[0] | (payload[1] << 8);
  const raw = payload.slice(2);
  if (raw.length % 4 !== 0) {
    throw new Error("寄存器数据长度非法");
  }
  const dv = new DataView(raw.buffer, raw.byteOffset, raw.byteLength);
  const n = raw.length / 4;
  const u32: number[] = [];
  const f32: number[] = [];
  for (let i = 0; i < n; i++) {
    const w = dv.getUint32(i * 4, true);
    u32.push(w >>> 0);
    f32.push(dv.getFloat32(i * 4, true));
  }
  return { addr, u32, f32 };
}
