"""
UART 基础冒烟验证：PING/GET_STATUS/寄存器读写/故障清除。
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import bx_frame
import registers
from verify_common import Link, VerifyLogger


def main() -> int:
    p = argparse.ArgumentParser(description="Smoke test for UART protocol")
    p.add_argument("--port", default="COM18")
    p.add_argument("--baud", type=int, default=1_000_000)
    p.add_argument("--log-dir", default="host_pc/logs")
    args = p.parse_args()

    logger = VerifyLogger(Path(args.log_dir), "smoke_uart")
    try:
        link = Link(args.port, args.baud)
    except Exception as e:
        print(f"open serial failed: {e}", file=sys.stderr)
        print(f"log: {logger.path}")
        return 3
    ok = True
    try:
        tests = [
            ("ping", bx_frame.CMD_PING, bx_frame.build_frame(bx_frame.CMD_PING), 1.0),
            ("get_status", bx_frame.CMD_GET_STATUS, bx_frame.build_frame(bx_frame.CMD_GET_STATUS), 1.0),
            ("reg_read_mode", bx_frame.CMD_REG_READ, bx_frame.build_reg_read(registers.REG_OP_MODE, 3), 1.0),
            ("fault_clear", bx_frame.CMD_FAULT_CLEAR, bx_frame.build_fault_clear(0xFFFFFFFF), 1.0),
        ]
        for name, cmd, frame, to in tests:
            rec = link.expect_ok(name, cmd, frame, timeout_s=to)
            logger.write(rec)
            print(f"{name}: ok={rec.ok} rsp=0x{rec.rsp_cmd:02X} t={rec.elapsed_ms:.2f}ms err={rec.err_code}")
            ok = ok and rec.ok

        rec = link.expect_ok(
            "reg_write_op_mode_idle",
            bx_frame.CMD_REG_WRITE,
            bx_frame.build_reg_write(registers.REG_OP_MODE, [2]),
            timeout_s=1.0,
        )
        logger.write(rec)
        print(f"reg_write_op_mode_idle: ok={rec.ok} rsp=0x{rec.rsp_cmd:02X} t={rec.elapsed_ms:.2f}ms err={rec.err_code}")
        ok = ok and rec.ok
    except Exception as e:
        print(f"smoke failed: {e}", file=sys.stderr)
        ok = False
    finally:
        link.close()
    print(f"log: {logger.path}")
    return 0 if ok else 2


if __name__ == "__main__":
    raise SystemExit(main())
