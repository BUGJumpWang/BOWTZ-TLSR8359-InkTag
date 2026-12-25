#!/usr/bin/env python3
"""Package an unchanged Telink native BIN for the InkTag WebUI parser."""
from __future__ import annotations
import argparse
import hashlib
import json
import pathlib
import struct
import zipfile
from check_telink_ota_bin import MAX_IMAGE_BYTES, validate

BOARD = 'tlsr8359_hanshow'
LAYOUT = 'layout-v1'
BOARD_SIGNATURE = 1397247060
LAYOUT_SIGNATURE = 827739220
VERSION = '5.3.6'
RELEASE_VERSION = 0x05030006


def build_manifest(data: bytes) -> dict:
    if len(data) > MAX_IMAGE_BYTES:
        raise ValueError(f'BIN is {len(data)} bytes; BOWTZ native OTA limit is {MAX_IMAGE_BYTES}')
    declared = struct.unpack_from('<I', data, 0x18)[0]
    return {
        'format': 'inktag-ota-v1',
        'transport': 'telink-fixed-recovery-v2',
        'board': BOARD,
        'layout': LAYOUT,
        'edition': 'InkTag',
        'release': VERSION,
        'releaseVersion': RELEASE_VERSION,
        'compatibilityEpoch': 1,
        'signature': {'required': False, 'algorithm': 'none', 'policy': 'crc-only'},
        'application': {
            'file': 'application.bin',
            'size': len(data),
            'transfer_size': len(data),
            'declared_size': declared,
            'crc32': struct.unpack_from('>I', data, len(data) - 4)[0],
            'active_address': 0,
            'sha256': hashlib.sha256(data).hexdigest(),
        },
    }


def package(source: pathlib.Path, destination: pathlib.Path) -> None:
    validate(source)
    data = source.read_bytes()
    manifest = json.dumps(build_manifest(data), ensure_ascii=False, separators=(',', ':')).encode('utf-8')
    destination.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(destination, 'w', compression=zipfile.ZIP_STORED) as archive:
        archive.writestr('manifest.json', manifest)
        archive.writestr('application.bin', data)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument('bin', type=pathlib.Path)
    parser.add_argument('zip', type=pathlib.Path)
    args = parser.parse_args()
    try:
        package(args.bin, args.zip)
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        parser.error(str(exc))
    print(f'[OTA ZIP OK] {args.zip}')
    print('  BIN bytes are preserved unchanged; CRC32 and SHA-256 recorded')
    print(f'  BOWTZ native OTA limit: {MAX_IMAGE_BYTES} bytes')
    print('  Recovery GATT compatibility and hardware transfer are not implied')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
