"""
与固件 App/Comm/transport.c 一致的帧编码与 CRC（CCITT-FALSE + zlib CRC32）
"""
from __future__ import annotations

import struct
import zlib
from typing import List, Optional, Tuple

COMM_PROTO_VER = 0x02
TR_SOF0 = 0xA5
TR_SOF1 = 0x5A

# 协议命令（与 protocol.h 一致）
CMD_PING = 0x01
CMD_GET_STATUS = 0x02
CMD_JOINT_CMD = 0x10
CMD_FW_START = 0x20
CMD_FW_DATA = 0x21
CMD_FW_COMMIT = 0x22
CMD_FW_ABORT = 0x23

CMD_REG_READ = 0x30
CMD_REG_WRITE = 0x31
CMD_FAULT_CLEAR = 0x32

CMD_RSP_OK_MASK = 0x80
CMD_RSP_ERR_MASK = 0xC0


def crc16_ccitt_block(data: bytes) -> int:
    crc = 0xFFFF
    for byte in data:
        crc ^= byte << 8
        for _ in range(8):
            if crc & 0x8000:
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF
            else:
                crc = (crc << 1) & 0xFFFF
    return crc


def build_frame(cmd: int, payload: bytes = b"") -> bytes:
    if len(payload) > 512:
        raise ValueError("payload too large")
    body = bytes([COMM_PROTO_VER, cmd & 0xFF, len(payload) & 0xFF, (len(payload) >> 8) & 0xFF]) + payload
    c = crc16_ccitt_block(body)
    return bytes([TR_SOF0, TR_SOF1]) + body + struct.pack("<H", c)


def build_reg_read(addr: int, count: int) -> bytes:
    """连续读取 count 个 u32 寄存器（与固件 CMD_REG_READ 一致）"""
    if count < 1 or count > 127:
        raise ValueError("count out of range")
    pl = struct.pack("<HB", addr & 0xFFFF, count & 0xFF)
    return build_frame(CMD_REG_READ, pl)


def build_reg_write(addr: int, values: List[int]) -> bytes:
    """写入连续 u32 列表（小端）"""
    count = len(values)
    if count < 1 or count > 127:
        raise ValueError("count out of range")
    pl = struct.pack("<HB", addr & 0xFFFF, count & 0xFF)
    for v in values:
        pl += struct.pack("<I", v & 0xFFFFFFFF)
    return build_frame(CMD_REG_WRITE, pl)


def build_fault_clear(mask: int) -> bytes:
    pl = struct.pack("<I", mask & 0xFFFFFFFF)
    return build_frame(CMD_FAULT_CLEAR, pl)


class FrameParser:
    """逐字节解析，与固件接收状态机等价"""

    def __init__(self) -> None:
        self._st = "SOF0"
        self._ver = 0
        self._cmd = 0
        self._ln = 0
        self._pay = bytearray()
        self._crc_lo = 0

    def feed(self, b: int) -> Optional[Tuple[int, bytes]]:
        b &= 0xFF
        if self._st == "SOF0":
            self._st = "SOF1" if b == TR_SOF0 else "SOF0"
            return None
        if self._st == "SOF1":
            if b == TR_SOF1:
                self._st = "VER"
            elif b == TR_SOF0:
                self._st = "SOF1"
            else:
                self._st = "SOF0"
            return None
        if self._st == "VER":
            self._ver = b
            if self._ver != COMM_PROTO_VER:
                self._st = "SOF0"
                return None
            self._st = "CMD"
            return None
        if self._st == "CMD":
            self._cmd = b
            self._st = "LEN0"
            return None
        if self._st == "LEN0":
            self._ln = b
            self._st = "LEN1"
            return None
        if self._st == "LEN1":
            self._ln |= b << 8
            if self._ln > 512:
                self._st = "SOF0"
                return None
            self._pay.clear()
            self._st = "PAY" if self._ln > 0 else "CRC0"
            return None
        if self._st == "PAY":
            self._pay.append(b)
            if len(self._pay) >= self._ln:
                self._st = "CRC0"
            return None
        if self._st == "CRC0":
            self._crc_lo = b
            self._st = "CRC1"
            return None
        if self._st == "CRC1":
            got = self._crc_lo | (b << 8)
            body = bytes([self._ver, self._cmd, self._ln & 0xFF, (self._ln >> 8) & 0xFF]) + bytes(self._pay)
            exp = crc16_ccitt_block(body)
            self._st = "SOF0"
            if got != exp:
                return None
            return (self._cmd, bytes(self._pay))
        self._st = "SOF0"
        return None


def crc32_ieee(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def build_fw_start(total_size: int, image_crc32: int) -> bytes:
    pl = struct.pack("<II", total_size & 0xFFFFFFFF, image_crc32 & 0xFFFFFFFF)
    return build_frame(CMD_FW_START, pl)


def build_fw_data(seq: int, chunk: bytes) -> bytes:
    if len(chunk) > 256:
        raise ValueError("chunk too large")
    pl = struct.pack("<HH", seq & 0xFFFF, len(chunk)) + chunk
    return build_frame(CMD_FW_DATA, pl)


def build_fw_commit() -> bytes:
    return build_frame(CMD_FW_COMMIT, b"")


def build_fw_abort() -> bytes:
    return build_frame(CMD_FW_ABORT, b"")
