#!/usr/bin/env python3
from pathlib import Path
import importlib.util
import struct
import tempfile
import zlib

module_path = Path(__file__).with_name("check_telink_ota_bin.py")
spec = importlib.util.spec_from_file_location("check_telink_ota_bin", module_path)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

# Match this project's actual BIN post-processor: CRC32 is appended big-endian.
bin_tools = module_path.parents[1] / "tlsr8359" / "firmware" / "make" / "tl_firmware_tools.py"
assert "struct.pack('>I', crc32_result)" in bin_tools.read_text(encoding="utf-8")


def make_image(payload_size=128, magic=b"KNLT", declared=None, corrupt_crc=False):
    image = bytearray(payload_size)
    image[8:12] = magic
    struct.pack_into("<I", image, 0x18, payload_size if declared is None else declared)
    crc = zlib.crc32(image) & 0xFFFFFFFF
    if corrupt_crc:
        crc ^= 1
    return bytes(image) + struct.pack(">I", crc)


with tempfile.TemporaryDirectory() as td:
    path = Path(td) / "test.bin"
    path.write_bytes(make_image())
    total, declared = module.validate(path)
    assert total == 132 and declared == 128

    path.write_bytes(make_image(corrupt_crc=True))
    try:
        module.validate(path)
        raise AssertionError("corrupted CRC was accepted")
    except ValueError as exc:
        assert "CRC32 mismatch" in str(exc)

    path.write_bytes(make_image(magic=b"NOPE"))
    try:
        module.validate(path)
        raise AssertionError("wrong startup header was accepted")
    except ValueError as exc:
        assert "startup magic" in str(exc)

    path.write_bytes(make_image(declared=224 * 1024 + 1))
    try:
        module.validate(path)
        raise AssertionError("oversized image header was accepted")
    except ValueError as exc:
        assert "exceeds OTA limit" in str(exc)

    oversized = make_image(payload_size=224 * 1024)
    path.write_bytes(oversized)
    try:
        module.validate(path)
        raise AssertionError("BIN exceeding the total OTA area including CRC was accepted")
    except ValueError as exc:
        assert "including CRC32" in str(exc)

print("[HOST OTA BIN TESTS OK] valid BIN, bad CRC, bad magic, oversize header")
