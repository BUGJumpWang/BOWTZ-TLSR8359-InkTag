from pathlib import Path

root = Path(__file__).resolve().parents[1]
overlay = root / "apply_overlay.py"
compat = (root / "wzbz_compat.c").read_text(encoding="utf-8")
source = overlay.read_text(encoding="utf-8")

for name in ("wzbz_compat.c", "wzbz_compat.h", "wzbz_legacy_ota.c", "wzbz_legacy_ota.h", "wzbz_storage.c", "wzbz_storage.h", "wzbz_scene_ui.c", "wzbz_scene_ui.h"):
    assert f'"{name}": "{name}"' in source
for name in ("wzbz_compat", "wzbz_legacy_ota", "wzbz_storage", "wzbz_scene_ui"):
    assert f'$(OUT_PATH)/{name}.o' in source

image_case = compat.split("case 0x05u:", 1)[1].split("case 0x06u:", 1)[0]
assert "scene = 5u" in image_case
assert "wzbz_legacy_ota_write" not in image_case
assert "wzbz_legacy_ota_att_write" in source
assert '#include "app_config.h"' in compat
assert '#include "app_config.h"' in (root / "wzbz_legacy_ota.c").read_text(encoding="utf-8")
assert "wzbz_compat_write" in source
assert "wzbz_compat_process(now,ble_get_connected());" in source
assert "!wzbz_compat_active()" in source

app = (root.parent / "tlsr8359" / "firmware" / "src" / "app.c").read_text(encoding="utf-8")
att = (root.parent / "tlsr8359" / "firmware" / "src" / "app_att.c").read_text(encoding="utf-8")
assert "wzbz_compat_process(now,ble_get_connected());" in app
assert "time_trime = 0" in (root / "time.c").read_text(encoding="utf-8")
assert "if (epd_update_state) (void)epd_state_handler();" in app
assert "my_WZBZ_ServiceUUID" in att and "my_WZBZ_OTA_ServiceUUID" in att
assert "&wzbz_compat_write" in att and "&wzbz_legacy_ota_att_write" in att
assert "&wzbz_inktag_att_write" in att
print("WZBZ overlay routing and source integration: PASS")
