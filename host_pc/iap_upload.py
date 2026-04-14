"""
通过 UART 发送应用区固件（与 bx_frame / Bootloader IAP 协议一致）。
用法: python iap_upload.py COM3 path/to/BXI_Hand_Motor.bin
      python iap_upload.py COM3 app.bin --from-app   # 设备正跑应用时先请求进 Bootloader
"""
from __future__ import annotations

import argparse
import sys
import time

import serial

import bx_frame
import registers


def main() -> int:
    p = argparse.ArgumentParser(description="IAP upload (FW_START / DATA / COMMIT)")
    p.add_argument("port", help="串口，如 COM3 或 /dev/ttyUSB0")
    p.add_argument("firmware", type=argparse.FileType("rb"), help="应用工程生成的 .bin")
    p.add_argument("--baud", type=int, default=1_000_000)
    p.add_argument("--chunk", type=int, default=128, help="分片大小，不超过 256")
    p.add_argument(
        "--from-app",
        action="store_true",
        help="当前为应用固件时：先写 REG_SYS_BOOTLOADER_REQ 使设备复位进 Bootloader，再重开端口并烧录（须 IDLE/OFF/FAULT）",
    )
    args = p.parse_args()

    chunk_sz = args.chunk
    if chunk_sz < 1 or chunk_sz > 256:
        print("chunk must be 1..256", file=sys.stderr)
        return 2

    data = args.firmware.read()
    args.firmware.close()
    img_crc = bx_frame.crc32_ieee(data)

    try:
        ser = serial.Serial(args.port.strip(), args.baud, timeout=0.1)
    except serial.SerialException as e:
        print(e, file=sys.stderr)
        return 1

    try:
        if args.from_app:
            ser.write(
                bx_frame.build_reg_write(
                    registers.REG_SYS_BOOTLOADER_REQ,
                    [registers.BOOT_IAP_REG_ARM_KEY],
                )
            )
            ser.flush()
            time.sleep(0.25)
            ser.close()
            time.sleep(0.6)
            try:
                ser = serial.Serial(args.port.strip(), args.baud, timeout=0.1)
            except serial.SerialException as e:
                print(f"复位后重开端口失败: {e}", file=sys.stderr)
                return 1
            print("已发送进 Bootloader 请求并重开端口，开始 IAP…")

        ser.write(bx_frame.build_fw_start(len(data), img_crc))
        time.sleep(0.05)
        seq = 0
        for i in range(0, len(data), chunk_sz):
            blk = data[i : i + chunk_sz]
            ser.write(bx_frame.build_fw_data(seq, blk))
            seq += 1
            time.sleep(0.002)
        ser.write(bx_frame.build_fw_commit())
        ser.flush()
        time.sleep(0.1)
    finally:
        ser.close()

    print(f"Sent {len(data)} bytes, CRC32=0x{img_crc:08X}, chunks={seq}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
