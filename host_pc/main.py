"""
灵巧手关节驱动器 — 简易上位机（UART，帧协议与固件分片）
"""
from __future__ import annotations

import sys
import threading
import time
from typing import List, Optional

import pygame
import serial
import serial.tools.list_ports

import bx_frame
import registers

W, H = 720, 520
BG = (28, 30, 34)
FG = (220, 222, 228)
ACC = (80, 160, 240)
FONT_SIZE = 18


def list_ports() -> List[str]:
    return [p.device for p in serial.tools.list_ports.comports()]


class SerialReader(threading.Thread):
    def __init__(self, ser: serial.Serial, log: List[str], lock: threading.Lock) -> None:
        super().__init__(daemon=True)
        self.ser = ser
        self.log = log
        self.lock = lock
        self.parser = bx_frame.FrameParser()

    def run(self) -> None:
        while self.ser.is_open:
            try:
                n = self.ser.in_waiting
                if n <= 0:
                    time.sleep(0.001)
                    continue
                raw = self.ser.read(n)
                for byte in raw:
                    r = self.parser.feed(byte)
                    if r is not None:
                        cmd, payload = r
                        with self.lock:
                            self.log.append(
                                f"RX cmd=0x{cmd:02X} len={len(payload)} {payload[:48]!r}"
                            )
            except Exception as e:
                with self.lock:
                    self.log.append(f"read err: {e}")
                break


def draw_log(screen: pygame.Surface, font: pygame.font.Font, lines: List[str], y0: int) -> None:
    y = y0
    for line in lines[-18:]:
        surf = font.render(line[:120], True, FG)
        screen.blit(surf, (16, y))
        y += FONT_SIZE + 2


def main() -> None:
    pygame.init()
    pygame.display.set_caption("BXI Hand Motor — Host (UART)")
    screen = pygame.display.set_mode((W, H))
    font = pygame.font.SysFont("consolas", FONT_SIZE)
    small = pygame.font.SysFont("consolas", 15)

    log: List[str] = []
    lock = threading.Lock()
    ser: Optional[serial.Serial] = None
    reader: Optional[SerialReader] = None

    ports = list_ports()
    port_input = ports[0] if ports else "COM3"
    baud = 1000000
    fw_path = sys.argv[1] if len(sys.argv) > 1 else ""

    clock = pygame.time.Clock()
    running = True

    def add_log(msg: str) -> None:
        with lock:
            log.append(msg)

    while running:
        for ev in pygame.event.get():
            if ev.type == pygame.QUIT:
                running = False
            elif ev.type == pygame.KEYDOWN:
                if ev.key == pygame.K_ESCAPE:
                    running = False
                elif ev.key == pygame.K_F1:
                    add_log("Ports: " + ", ".join(list_ports()) or "(none)")
                elif ev.key == pygame.K_RETURN:
                    port_input = port_input.strip() or port_input
                    add_log(f"Port set to {port_input}")
                elif ev.key == pygame.K_BACKSPACE:
                    port_input = port_input[:-1]
                elif ev.unicode and ev.unicode.isprintable() and ev.key not in (
                    pygame.K_p,
                    pygame.K_s,
                    pygame.K_j,
                    pygame.K_f,
                    pygame.K_a,
                ):
                    port_input += ev.unicode
                elif ev.key == pygame.K_F2:
                    if ser and ser.is_open:
                        add_log("Already connected — F3 disconnect")
                    else:
                        try:
                            ser = serial.Serial(port_input.strip(), baud, timeout=0.05)
                            reader = SerialReader(ser, log, lock)
                            reader.start()
                            add_log(f"Connected {port_input.strip()} @ {baud}")
                        except Exception as e:
                            add_log(f"Connect failed: {e}")
                elif ev.key == pygame.K_F3:
                    if ser and ser.is_open:
                        ser.close()
                        ser = None
                        reader = None
                        add_log("Disconnected")
                elif ev.key == pygame.K_p and ser and ser.is_open:
                    ser.write(bx_frame.build_frame(bx_frame.CMD_PING))
                    add_log("TX PING")
                elif ev.key == pygame.K_s and ser and ser.is_open:
                    ser.write(bx_frame.build_frame(bx_frame.CMD_GET_STATUS))
                    add_log("TX GET_STATUS")
                elif ev.key == pygame.K_j and ser and ser.is_open:
                    ser.write(bx_frame.build_frame(bx_frame.CMD_JOINT_CMD, b"\x01\x02\x03\x04"))
                    add_log("TX JOINT_CMD")
                elif ev.key == pygame.K_a and ser and ser.is_open:
                    ser.write(bx_frame.build_fw_abort())
                    add_log("TX FW_ABORT")
                elif ev.key == pygame.K_F4 and ser and ser.is_open:
                    ser.write(bx_frame.build_reg_read(0x0010, 3))
                    add_log("TX REG_READ 0x0010 x3 (OpMode/Ctrl/Status)")
                elif ev.key == pygame.K_F5 and ser and ser.is_open:
                    ser.write(bx_frame.build_reg_read(0x0080, 2))
                    add_log("TX REG_READ 0x0080 x2 (Fault live/latched)")
                elif ev.key == pygame.K_F6 and ser and ser.is_open:
                    ser.write(bx_frame.build_fault_clear(0xFFFFFFFF))
                    add_log("TX FAULT_CLEAR all bits")
                elif ev.key == pygame.K_F7 and ser and ser.is_open:
                    ser.write(
                        bx_frame.build_reg_write(
                            registers.REG_SYS_BOOTLOADER_REQ,
                            [registers.BOOT_IAP_REG_ARM_KEY],
                        )
                    )
                    add_log("TX REG_WRITE 0x0004 → Bootloader（须 IDLE/OFF/FAULT，设备将复位）")
                elif ev.key == pygame.K_f:
                    if not ser or not ser.is_open:
                        add_log("Connect first (F2)")
                    elif not fw_path:
                        add_log("用法: python main.py <firmware.bin>")
                    else:
                        try:
                            with open(fw_path, "rb") as f:
                                data = f.read()
                            img_crc = bx_frame.crc32_ieee(data)
                            ser.write(bx_frame.build_fw_start(len(data), img_crc))
                            add_log(f"TX FW_START size={len(data)} crc=0x{img_crc:08X}")
                            seq = 0
                            chunk_sz = 128
                            for i in range(0, len(data), chunk_sz):
                                blk = data[i : i + chunk_sz]
                                ser.write(bx_frame.build_fw_data(seq, blk))
                                seq += 1
                                time.sleep(0.002)
                            ser.write(bx_frame.build_fw_commit())
                            add_log("TX FW_COMMIT")
                        except Exception as e:
                            add_log(f"FW send error: {e}")

        screen.fill(BG)
        hints = [
            "Type port [Enter] | [F2] connect | [F3] disconnect | [P] ping | [S] status | [J] joint | [F] fw | [A] abort",
            "[F4] REG mode/ctrl/status | [F5] REG faults | [F6] fault clear | [F7] 请求进 Bootloader | [F1] ports | [Esc] quit",
            f"Port: {port_input}",
        ]
        y = 8
        for h in hints:
            screen.blit(small.render(h, True, ACC), (16, y))
            y += 18
        y += 6
        screen.blit(font.render("Log:", True, FG), (16, y))
        y += 22
        with lock:
            draw_log(screen, small, log, y)

        pygame.display.flip()
        clock.tick(30)

    if ser and ser.is_open:
        ser.close()
    pygame.quit()


if __name__ == "__main__":
    main()
