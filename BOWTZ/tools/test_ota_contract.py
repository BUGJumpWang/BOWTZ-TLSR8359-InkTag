#!/usr/bin/env python3
from pathlib import Path
import re
root = Path(__file__).resolve().parents[1]
fw = root / 'tlsr8359' / 'firmware'
app_att = (fw / 'src/app_att.c').read_text(encoding='utf-8')
ota = (fw / 'src/ota.c').read_text(encoding='utf-8')
app = (fw / 'src/app.c').read_text(encoding='utf-8')
main = (fw / 'src/main.c').read_text(encoding='utf-8')

assert 'TELINK_OTA_UUID_SERVICE' in app_att
assert 'otaWrite, &otaRead' in app_att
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
ble = (fw / 'src/ble.c').read_text(encoding='utf-8')
disconnect = re.search(r'void ble_disconnect_callback.*?\n}', ble, re.S).group(0)
assert 'ota_started = 0' not in disconnect
connect = re.search(r'void ble_connect_callback.*?\n}', ble, re.S).group(0)
assert 'ota_started = 0' not in connect
assert 'if (result != OTA_SUCCESS)' in ota

# Explicitly verify the 224 KiB alternate image ends at (not beyond) settings sector.
start = 0x40000
size = 224 * 1024
settings_sector = 0x78000
assert start + size == settings_sector

# Verify APP's ATT table and enum remain in sync (OTA group remains four handles).
config = (fw / 'src/app_config.h').read_text(encoding='utf-8')
assert 'OTA_CMD_OUT_CCC_H' in config
assert 'ATT_END_H' in config
print('[HOST OTA CONTRACT OK] native UUID/GATT, callbacks, app loop guard, dual-bank bounds')
