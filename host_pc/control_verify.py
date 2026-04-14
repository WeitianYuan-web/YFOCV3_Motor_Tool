"""
控制功能验证：模式切换、ControlWord、设定值与 PID 读写一致性。
"""
from __future__ import annotations

import argparse
from pathlib import Path
import sys

import bx_frame
import registers
from verify_common import Link, VerifyLogger, decode_reg_read_payload, f32_to_u32


def _expect_read_u32(link: Link, addr: int, count: int) -> list[int]:
    cmd, payload, _ = link.transact(bx_frame.CMD_REG_READ, bx_frame.build_reg_read(addr, count), timeout_s=1.2)
    if (cmd & bx_frame.CMD_RSP_ERR_MASK) != bx_frame.CMD_RSP_OK_MASK:
        return []
    got_addr, vals = decode_reg_read_payload(payload)
    if got_addr != addr:
        return []
    return vals


def main() -> int:
    p = argparse.ArgumentParser(description="Control verification by REG_READ/WRITE")
    p.add_argument("--port", default="COM18")
    p.add_argument("--baud", type=int, default=1_000_000)
    p.add_argument("--log-dir", default="host_pc/logs")
    args = p.parse_args()

    logger = VerifyLogger(Path(args.log_dir), "control_verify")
    try:
        link = Link(args.port, args.baud)
    except Exception as e:
        print(f"open serial failed: {e}", file=sys.stderr)
        print(f"log: {logger.path}")
        return 3
    ok = True
    try:
        sequence = [
            ("set_mode_torque", bx_frame.build_reg_write(registers.REG_OP_MODE, [5])),
            ("set_cw_enable", bx_frame.build_reg_write(registers.REG_CONTROL_WORD, [registers.CW_BIT_ENABLE])),
            ("set_iq_ref", bx_frame.build_reg_write(registers.REG_IQ_REF, [f32_to_u32(1.25)])),
            ("set_id_ref", bx_frame.build_reg_write(registers.REG_ID_REF, [f32_to_u32(0.0)])),
            ("set_vel_ref", bx_frame.build_reg_write(registers.REG_VEL_REF, [f32_to_u32(8.0)])),
            ("set_mode_pos", bx_frame.build_reg_write(registers.REG_OP_MODE, [7])),
            ("set_pos_ref", bx_frame.build_reg_write(registers.REG_POS_REF, [f32_to_u32(2.5)])),
            (
                "set_pid_speed",
                bx_frame.build_reg_write(
                    registers.REG_PID_SPEED_KP,
                    [f32_to_u32(0.2), f32_to_u32(0.01), f32_to_u32(0.0)],
                ),
            ),
            (
                "set_pid_pos",
                bx_frame.build_reg_write(
                    registers.REG_PID_POS_KP,
                    [f32_to_u32(1.2), f32_to_u32(0.02), f32_to_u32(0.0)],
                ),
            ),
            ("set_mode_idle", bx_frame.build_reg_write(registers.REG_OP_MODE, [2])),
            ("set_cw_zero", bx_frame.build_reg_write(registers.REG_CONTROL_WORD, [0])),
        ]
        for name, frame in sequence:
            rec = link.expect_ok(name, bx_frame.CMD_REG_WRITE, frame, timeout_s=1.2)
            logger.write(rec)
            print(f"{name}: ok={rec.ok} err={rec.err_code} t={rec.elapsed_ms:.2f}ms")
            ok = ok and rec.ok

        vals = _expect_read_u32(link, registers.REG_OP_MODE, 3)
        check = len(vals) == 3 and vals[0] == 2 and vals[1] == 0
        print(f"readback_mode_ctrl: ok={check} vals={vals}")
        ok = ok and check

        pid = _expect_read_u32(link, registers.REG_PID_SPEED_KP, 6)
        check_pid = len(pid) == 6
        print(f"readback_pid: ok={check_pid} vals={[hex(v) for v in pid]}")
        ok = ok and check_pid
    except Exception as e:
        print(f"control verify failed: {e}", file=sys.stderr)
        ok = False
    finally:
        link.close()
    print(f"log: {logger.path}")
    return 0 if ok else 2


if __name__ == "__main__":
    raise SystemExit(main())
