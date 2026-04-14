"""
COM18 原始监听工具：打印时间戳、ASCII 与 HEX。
"""
from __future__ import annotations

import argparse
import time

import serial


def _to_hex(data: bytes) -> str:
    return " ".join(f"{b:02X}" for b in data)


def _to_ascii(data: bytes) -> str:
    return "".join(chr(b) if 32 <= b <= 126 else "." for b in data)


def main() -> int:
    p = argparse.ArgumentParser(description="Raw COM listener")
    p.add_argument("--port", default="COM18")
    p.add_argument("--baud", type=int, default=1_000_000)
    p.add_argument("--seconds", type=float, default=8.0)
    p.add_argument("--timeout", type=float, default=0.1)
    args = p.parse_args()

    ser = serial.Serial(args.port, args.baud, timeout=args.timeout)
    t_end = time.time() + max(0.1, args.seconds)
    count = 0
    total = 0
    try:
        print(f"[listener] open {args.port} @ {args.baud}, window={args.seconds:.1f}s")
        while time.time() < t_end:
            n = ser.in_waiting
            raw = ser.read(n if n > 0 else 256)
            if not raw:
                continue
            count += 1
            total += len(raw)
            ts = time.strftime("%H:%M:%S")
            print(f"[{ts}] len={len(raw):03d} ascii='{_to_ascii(raw)}' hex={_to_hex(raw)}")
    finally:
        ser.close()
    print(f"[listener] done chunks={count} bytes={total}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
