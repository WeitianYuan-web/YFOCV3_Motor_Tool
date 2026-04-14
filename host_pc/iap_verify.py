"""
IAP 全流程验证：应用态请求进入 Bootloader + FW_START/DATA/COMMIT。
"""
from __future__ import annotations

import argparse
import time
import sys
from pathlib import Path

import bx_frame
import registers
from verify_common import Link, VerifyLogger


def main() -> int:
    p = argparse.ArgumentParser(description="IAP verify over UART")
    p.add_argument("--port", default="COM18")
    p.add_argument("--baud", type=int, default=1_000_000)
    p.add_argument("--fw", required=True, help="app .bin path")
    p.add_argument("--from-app", action="store_true")
    p.add_argument("--chunk", type=int, default=128)
    p.add_argument("--log-dir", default="host_pc/logs")
    args = p.parse_args()

    fw = Path(args.fw)
    data = fw.read_bytes()
    crc = bx_frame.crc32_ieee(data)
    logger = VerifyLogger(Path(args.log_dir), "iap_verify")

    ok = True
    try:
        link = Link(args.port, args.baud)
    except Exception as e:
        print(f"open serial failed: {e}", file=sys.stderr)
        print(f"log: {logger.path}")
        return 3
    try:
        if args.from_app:
            rec = link.expect_ok(
                "request_bootloader",
                bx_frame.CMD_REG_WRITE,
                bx_frame.build_reg_write(registers.REG_SYS_BOOTLOADER_REQ, [registers.BOOT_IAP_REG_ARM_KEY]),
                timeout_s=2.0,
            )
            logger.write(rec)
            print(f"request_bootloader: ok={rec.ok} err={rec.err_code}")
            ok = ok and rec.ok
            link.close()
            time.sleep(1.0)
            link = Link(args.port, args.baud)
            time.sleep(0.2)

        rec = link.expect_ok("fw_start", bx_frame.CMD_FW_START, bx_frame.build_fw_start(len(data), crc), timeout_s=6.0)
        logger.write(rec)
        print(f"fw_start: ok={rec.ok} err={rec.err_code} t={rec.elapsed_ms:.2f}ms")
        ok = ok and rec.ok

        seq = 0
        for off in range(0, len(data), args.chunk):
            blk = data[off : off + args.chunk]
            rec = link.expect_ok("fw_data", bx_frame.CMD_FW_DATA, bx_frame.build_fw_data(seq, blk), timeout_s=3.0)
            logger.write(rec)
            if not rec.ok:
                ok = False
                print(f"fw_data seq={seq}: failed err={rec.err_code}")
                break
            seq += 1

        if ok:
            rec = link.expect_ok("fw_commit", bx_frame.CMD_FW_COMMIT, bx_frame.build_fw_commit(), timeout_s=6.0)
            logger.write(rec)
            print(f"fw_commit: ok={rec.ok} err={rec.err_code} t={rec.elapsed_ms:.2f}ms")
            ok = ok and rec.ok
    except Exception as e:
        print(f"iap verify failed: {e}", file=sys.stderr)
        ok = False
    finally:
        link.close()
    print(f"log: {logger.path}")
    return 0 if ok else 2


if __name__ == "__main__":
    raise SystemExit(main())
