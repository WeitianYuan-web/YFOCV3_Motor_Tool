"""
UART2 RX 路径联调脚本：
1) 向串口发送多次 PING 帧；
2) 通过 arm-none-eabi-gdb 读取固件计数器前后差值；
3) 判断“串口是否收到字节”与“传输层是否判错”。
"""
from __future__ import annotations

import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

import serial

import bx_frame


def _gdb_eval(elf: Path, expr: str) -> int:
    cmd = [
        "arm-none-eabi-gdb",
        str(elf),
        "-q",
        "-batch",
        "-ex",
        "target remote :3333",
        "-ex",
        "monitor halt",
        "-ex",
        f"p {expr}",
        "-ex",
        "detach",   # OpenOCD 在 GDB detach 时自动恢复目标运行，不复位计数器
        "-ex",
        "quit",
    ]
    out = subprocess.check_output(cmd, text=True, stderr=subprocess.STDOUT, encoding="utf-8", errors="ignore")
    m = re.search(r"\$\d+\s*=\s*(-?\d+)", out)
    if not m:
        raise RuntimeError(f"gdb parse failed for {expr}:\n{out}")
    return int(m.group(1))


def _read_counters(elf: Path) -> tuple[int, int, int, int]:
    # 直接读变量（避免 dead-code 消除掉 getter 函数）
    rx_isr  = _gdb_eval(elf, "*(unsigned int*)0x20000a04")   # s_rx_isr_total
    rx_task = _gdb_eval(elf, "CommTask_GetUartBytesTotal()")
    terr    = _gdb_eval(elf, "Transport_GetRxErrorCount()")
    ovf     = _gdb_eval(elf, "Phy_Uart_GetRxOverflowCount()")
    return rx_isr, rx_task, terr, ovf


def main() -> int:
    p = argparse.ArgumentParser(description="Debug UART RX path with serial send + GDB counters")
    p.add_argument("--port", default="COM18")
    p.add_argument("--baud", type=int, default=1_000_000)
    p.add_argument("--elf", default="build/Debug/BXI_Hand_Motor.elf")
    p.add_argument("--count", type=int, default=200)
    p.add_argument("--interval-ms", type=float, default=5.0)
    args = p.parse_args()

    elf = Path(args.elf)
    if not elf.exists():
        print(f"elf not found: {elf}", file=sys.stderr)
        return 2

    before = _read_counters(elf)
    print(f"before: rx_isr={before[0]} uart_bytes={before[1]} rx_err={before[2]} rx_ovf={before[3]}")

    frame = bx_frame.build_frame(bx_frame.CMD_PING)
    try:
        ser = serial.Serial(args.port, args.baud, timeout=0.05)
    except Exception as e:
        print(f"open serial failed: {e}", file=sys.stderr)
        return 3
    try:
        ser.reset_input_buffer()
        for _ in range(max(1, args.count)):
            ser.write(frame)
            ser.flush()
            time.sleep(max(0.0, args.interval_ms) / 1000.0)
    finally:
        ser.close()

    time.sleep(0.1)
    after = _read_counters(elf)
    d_isr  = after[0] - before[0]
    d_task = after[1] - before[1]
    d_err  = after[2] - before[2]
    d_ovf  = after[3] - before[3]
    print(f"after : rx_isr={after[0]} uart_bytes={after[1]} rx_err={after[2]} rx_ovf={after[3]}")
    print(f"delta : rx_isr={d_isr} uart_bytes={d_task} rx_err={d_err} rx_ovf={d_ovf}")

    if d_isr <= 0:
        print("diag: RXNE ISR 从未触发——USART2 外设未收到字节（确认接线或波特率）。")
        return 4
    if d_task <= 0:
        print("diag: RXNE ISR 有字节，但 CommTask_OnTick 未消费——检查 TIM6/RxPop 路径。")
        return 5
    if d_err > 0:
        print(f"diag: 协议层报错 {d_err} 次——帧格式/CRC/版本不匹配，开始协议调试。")
        return 6
    print("diag: RX 全链路通畅，无传输错误。")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
