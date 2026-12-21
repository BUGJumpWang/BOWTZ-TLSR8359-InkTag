#!/usr/bin/env python3
"""Validate a Telink TLSR8359 BOWTZ dual-bank OTA BIN before distribution."""
from __future__ import annotations
import argparse
import pathlib
import struct
import sys
import zlib

MAX_IMAGE_BYTES = 224 * 1024  # Includes the appended 4-byte CRC32
MAGIC_OFFSET = 0x08
SIZE_OFFSET = 0x18
MAGIC = 0x544C4E4B  # startup header word, little-endian bytes: 4b 4e 4c 54


def validate(path: pathlib.Path) -> tuple[int, int]:
    data = path.read_bytes()
    if len(data) < 32 + 4:
        raise ValueError("BIN is too small to contain a Telink startup header and CRC32")
    magic = struct.unpack_from("<I", data, MAGIC_OFFSET)[0]
    if magic != MAGIC:
        raise ValueError(f"wrong Telink startup magic at 0x08: 0x{magic:08X}")
    declared_size = struct.unpack_from("<I", data, SIZE_OFFSET)[0]
    payload = data[:-4]
    stored_crc = struct.unpack_from(">I", data, len(data) - 4)[0]
    actual_crc = zlib.crc32(payload) & 0xFFFFFFFF
    if stored_crc != actual_crc:
        raise ValueError(f"CRC32 mismatch: stored 0x{stored_crc:08X}, calculated 0x{actual_crc:08X}")
    if not declared_size:
        raise ValueError("startup header _bin_size_ is zero")
    if declared_size > MAX_IMAGE_BYTES:
        raise ValueError(f"startup header size {declared_size} exceeds OTA limit {MAX_IMAGE_BYTES}")
    if len(data) > MAX_IMAGE_BYTES:
        raise ValueError(f"BIN total size {len(data)} (including CRC32) exceeds OTA limit {MAX_IMAGE_BYTES}")
    if declared_size > len(payload):
        raise ValueError(f"startup header size {declared_size} exceeds BIN payload {len(payload)}")
    return len(data), declared_size


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("bin", type=pathlib.Path)
    args = parser.parse_args()
    try:
        total, declared = validate(args.bin)
    except (OSError, ValueError) as exc:
        print(f"[OTA BIN ERROR] {exc}", file=sys.stderr)
        return 2
    print(f"[OTA BIN OK] {args.bin}")
    print(f"  File size: {total} bytes (includes 4-byte CRC32)")
    print(f"  Header _bin_size_: {declared} bytes")
    print(f"  OTA limit: {MAX_IMAGE_BYTES} bytes")
    print("  Telink startup magic and CRC32: OK")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
