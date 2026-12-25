from pathlib import Path
import hashlib
import json
import tempfile
import zipfile
from package_telink_webui_ota import MAX_IMAGE_BYTES, build_manifest, package
from check_telink_ota_bin import validate

root = Path(__file__).resolve().parents[1]
sample = root.parent / 'Beta' / 'release' / 'v5.3.41' / 'BOWTZ_InkTag_v5.3.41_full.bin'
if not sample.is_file():
    raise SystemExit(f'missing archived valid BIN: {sample}')
validate(sample)
source = sample.read_bytes()
manifest = build_manifest(source)
assert manifest['format'] == 'inktag-ota-v1'
assert manifest['transport'] == 'telink-fixed-recovery-v2'
assert manifest['signature'] == {'required': False, 'algorithm': 'none', 'policy': 'crc-only'}
assert manifest['application']['size'] == len(source)
assert manifest['application']['active_address'] == 0
assert manifest['application']['sha256'] == hashlib.sha256(source).hexdigest()
with tempfile.TemporaryDirectory(prefix='telink-webui-ota-') as temporary:
    output = Path(temporary) / 'firmware.zip'
    package(sample, output)
    with zipfile.ZipFile(output) as archive:
        assert archive.namelist() == ['manifest.json', 'application.bin']
        assert all(entry.compress_type == zipfile.ZIP_STORED for entry in archive.infolist())
        packed_manifest = json.loads(archive.read('manifest.json'))
        packed_bin = archive.read('application.bin')
        assert packed_manifest == manifest
        assert packed_bin == source
try:
    build_manifest(b'\xff' * (MAX_IMAGE_BYTES + 1))
except ValueError:
    pass
else:
    raise AssertionError('oversized package payload was accepted')
print('WebUI Telink OTA ZIP wrapper schema, stored entries, exact BIN preservation, and 192 KiB cap: PASS')
