"""
长稳压力验证：循环读取状态与关键寄存器，统计超时与延迟分位。
"""
from __future__ import annotations

import argparse
import statistics
import time
from pathlib import Path

import bx_frame
import registers
from verify_common import Link, VerifyLogger


def main() -> int:
    p = argparse.ArgumentParser(description="Long-run UART stress test")
    p.add_argument("--port", default="COM18")
    p.add_argument("--baud", type=int, default=1_000_000)
    p.add_argument("--seconds", type=int, default=30)
    p.add_argument("--log-dir", default="host_pc/logs")
    args = p.parse_args()

    logger = VerifyLogger(Path(args.log_dir), "long_run")
    link = Link(args.port, args.baud)
    lat = []
    err = 0
    end_ts = time.monotonic() + max(1, args.seconds)
    try:
        while time.monotonic() < end_ts:
            rec1 = link.expect_ok("ping", bx_frame.CMD_PING, bx_frame.build_frame(bx_frame.CMD_PING), timeout_s=0.8)
            logger.write(rec1)
            rec2 = link.expect_ok(
                "reg_read_mode",
                bx_frame.CMD_REG_READ,
                bx_frame.build_reg_read(registers.REG_OP_MODE, 3),
                timeout_s=0.8,
            )
            logger.write(rec2)
            rec3 = link.expect_ok(
                "reg_read_perf",
                bx_frame.CMD_REG_READ,
                bx_frame.build_reg_read(registers.REG_PERF_COMM_TICKS, 8),
                timeout_s=0.8,
            )
            logger.write(rec3)
            for r in (rec1, rec2, rec3):
                if r.ok:
                    lat.append(r.elapsed_ms)
                else:
                    err += 1
    except Exception:
        err += 1
    finally:
        link.close()

    if lat:
        p95 = statistics.quantiles(lat, n=20)[18] if len(lat) >= 20 else max(lat)
        p99 = statistics.quantiles(lat, n=100)[98] if len(lat) >= 100 else max(lat)
        print(f"samples={len(lat)} err={err} mean={statistics.mean(lat):.2f}ms p95={p95:.2f}ms p99={p99:.2f}ms max={max(lat):.2f}ms")
    else:
        print(f"samples=0 err={err}")
    print(f"log: {logger.path}")
    return 0 if err == 0 else 2


if __name__ == "__main__":
    raise SystemExit(main())
