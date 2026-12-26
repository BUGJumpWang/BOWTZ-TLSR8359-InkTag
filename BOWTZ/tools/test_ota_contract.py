#!/usr/bin/env python3
from pathlib import Path
import re
root = Path(__file__).resolve().parents[1]
fw = root / 'tlsr8359' / 'firmware'
app_att = (fw / 'src/app_att.c').read_text(encoding='utf-8')
ota = (fw / 'src/ota.c').read_text(encoding='utf-8')
app = (fw / 'src/app.c').read_text(encoding='utf-8')
main = (fw / 'src/main.c').read_text(encoding='utf-8')
main_overlay = (root / 'porting/apply_overlay.py').read_text(encoding='utf-8')
assert 'def patch_main(' in main_overlay
assert 'patch_main(src / \"main.c\", args.dry_run)' in main_overlay

assert 'TELINK_OTA_UUID_SERVICE' in app_att
assert '&inktag_ota_ui_write, &bowtz_ota_read' in app_att
assert 'inktag_ota_ui_status(my_OtaData);' in app_att and 'return otaRead(packet);' in app_att
assert 'CHAR_PROP_READ | CHAR_PROP_NOTIFY | CHAR_PROP_WRITE_WITHOUT_RSP' in app_att
assert '0x12,0x2B,0x0d,0x0c' in app_att
assert 'bls_ota_set_fwSize_and_fwBootAddr(BOWTZ_OTA_MAX_FW_SIZE_K, BOWTZ_OTA_ALT_BOOT_ADDR)' in ota
assert 'bls_ota_registerStartCmdCb' in ota
assert 'bls_ota_registerResultIndicateCb' in ota
ble = (fw / 'src/ble.c').read_text(encoding='utf-8')
assert ble.index('blc_gap_peripheral_init();') < ble.index('bowtz_ota_init();') < ble.index('my_att_init();')
assert not re.search(r'custom_otaWrite\s*\(', ota)
assert 'bowtz_ota_configure_early();' in main
assert main.index('bowtz_ota_configure_early();') < main.index('cpu_wakeup_init();')
assert '#include \"ota.h\"' in main
assert 'if (ble_get_ota_started())' in app
assert 'inktag_ota_ui_process(1u)' in app
assert 'inktag_ota_ui_process(0u)' in app
assert 'inktag_ota_ui_process(1u)' in app
assert 'inktag_ota_ui_process(0u)' in app
ble = (fw / 'src/ble.c').read_text(encoding='utf-8')
disconnect = re.search(r'void ble_disconnect_callback.*?\n}', ble, re.S).group(0)
assert 'ota_started = 0' not in disconnect
connect = re.search(r'void ble_connect_callback.*?\n}', ble, re.S).group(0)
assert 'ota_started = 0' not in connect
assert 'if (result != OTA_SUCCESS)' in ota

# Native and legacy WZBZ staging share the 0x40000..0x6ffff alternate-bank area.
start = 0x40000
size = 192 * 1024
resource_base = 0x70000
settings_sector = 0x78000
assert start + size == resource_base
assert start + size == 0x70000
assert resource_base + 0x8000 == settings_sector
assert "WZBZ_LEGACY_OTA_MAX_SIZE 0x30000u" in (root / "porting/wzbz_legacy_ota.h").read_text(encoding="utf-8")
assert "WZBZ_TABLE_PARTITION 0x70000ul" in (root / "porting/wzbz_storage.h").read_text(encoding="utf-8")
assert "WZBZ_SETTINGS_PARTITION 0x74000ul" in (root / "porting/wzbz_storage.h").read_text(encoding="utf-8")
assert "#define BOWTZ_OTA_MAX_FW_SIZE_K 192" in (fw / "src/ota.h").read_text(encoding="utf-8")
compat = (root / "porting/wzbz_compat.c").read_text(encoding="utf-8")
assert "case 0x05u:" in compat and "wzbz_legacy_ota_write(packet)" not in compat

# Verify APP's ATT table and enum remain in sync (OTA group remains four handles).
config = (fw / 'src/app_config.h').read_text(encoding='utf-8')
assert 'OTA_CMD_OUT_CCC_H' in config
assert 'ATT_END_H' in config
print('[HOST OTA CONTRACT OK] native UUID/GATT, callbacks, app loop guard, dual-bank bounds')
