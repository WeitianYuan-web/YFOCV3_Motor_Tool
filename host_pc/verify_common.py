"""
UART 协议验证公共库：串口事务、寄存器编解码、结构化日志。
"""
from __future__ import annotations

import json
import struct
import time
from dataclasses import dataclass
from pathlib import Path
from typing import List, Optional, Tuple

import serial

import bx_frame


def _ok_rsp(cmd: int) -> bool:
    return (cmd & bx_frame.CMD_RSP_ERR_MASK) == bx_frame.CMD_RSP_OK_MASK


def _err_rsp(cmd: int) -> bool:
    return (cmd & bx_frame.CMD_RSP_ERR_MASK) == bx_frame.CMD_RSP_ERR_MASK


@dataclass
class TxRxRecord:
    name: str
    req_cmd: int
    rsp_cmd: int
    ok: bool
    elapsed_ms: float
    err_code: Optional[int] = None
    detail: str = ""


class VerifyLogger:
    def __init__(self, log_dir: Path, suite_name: str) -> None:
        log_dir.mkdir(parents=True, exist_ok=True)
        ts = time.strftime("%Y%m%d_%H%M%S")
        self.path = log_dir / f"{suite_name}_{ts}.jsonl"

    def write(self, rec: TxRxRecord) -> None:
        obj = {
            "ts": time.time(),
            "name": rec.name,
            "req_cmd": rec.req_cmd,
            "rsp_cmd": rec.rsp_cmd,
            "ok": rec.ok,
            "elapsed_ms": round(rec.elapsed_ms, 3),
            "err_code": rec.err_code,
            "detail": rec.detail,
        }
        with self.path.open("a", encoding="utf-8") as f:
            f.write(json.dumps(obj, ensure_ascii=False) + "\n")


class Link:
    def __init__(self, port: str, baud: int, timeout_s: float = 0.02) -> None:
        self.ser = serial.Serial(port, baud, timeout=timeout_s)
        self.parser = bx_frame.FrameParser()

    def close(self) -> None:
        if self.ser.is_open:
            self.ser.close()

    def _read_frame(self, timeout_s: float) -> Tuple[int, bytes]:
        t0 = time.monotonic()
        while time.monotonic() - t0 < timeout_s:
            n = self.ser.in_waiting
            if n <= 0:
                time.sleep(0.001)
                continue
            raw = self.ser.read(n)
            for b in raw:
                r = self.parser.feed(b)
                if r is not None:
                    return r
        raise TimeoutError(f"wait frame timeout {timeout_s:.3f}s")

    def transact(self, req_cmd: int, frame: bytes, timeout_s: float = 1.0) -> Tuple[int, bytes, float]:
        self.ser.reset_input_buffer()
        t0 = time.perf_counter()
        self.ser.write(frame)
        self.ser.flush()
        while True:
            cmd, payload = self._read_frame(timeout_s)
            if (cmd & 0x3F) == (req_cmd & 0x3F):
                dt = (time.perf_counter() - t0) * 1000.0
                return cmd, payload, dt

    def expect_ok(self, name: str, req_cmd: int, frame: bytes, timeout_s: float = 1.0) -> TxRxRecord:
        cmd, payload, dt = self.transact(req_cmd, frame, timeout_s=timeout_s)
        if _ok_rsp(cmd):
            return TxRxRecord(name=name, req_cmd=req_cmd, rsp_cmd=cmd, ok=True, elapsed_ms=dt, detail=f"len={len(payload)}")
        if _err_rsp(cmd):
            ec = payload[0] if len(payload) >= 1 else None
            return TxRxRecord(name=name, req_cmd=req_cmd, rsp_cmd=cmd, ok=False, elapsed_ms=dt, err_code=ec, detail="device err")
        return TxRxRecord(name=name, req_cmd=req_cmd, rsp_cmd=cmd, ok=False, elapsed_ms=dt, detail="unknown rsp")


def u32_to_f32(v: int) -> float:
    return struct.unpack("<f", struct.pack("<I", v & 0xFFFFFFFF))[0]


def f32_to_u32(v: float) -> int:
    return struct.unpack("<I", struct.pack("<f", float(v)))[0]


def decode_reg_read_payload(payload: bytes) -> Tuple[int, List[int]]:
    if len(payload) < 2:
        raise ValueError("payload too short")
    addr = payload[0] | (payload[1] << 8)
    data = payload[2:]
    if len(data) % 4 != 0:
        raise ValueError("payload len invalid")
    out = []
    for i in range(0, len(data), 4):
        out.append(int.from_bytes(data[i : i + 4], "little"))
    return addr, out
