#!/usr/bin/env python3
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
ble = (root.parent / "tlsr8359" / "firmware" / "src" / "ble.c").read_text(encoding="utf-8")
app = (root.parent / "tlsr8359" / "firmware" / "src" / "app.c").read_text(encoding="utf-8")
adapter = (root.parent / "tlsr8359" / "firmware" / "src" / "inktag_telink_ble.c").read_text(encoding="utf-8")
header = (root.parent / "tlsr8359" / "firmware" / "src" / "inktag_telink_ble.h").read_text(encoding="utf-8")

connect = re.search(r"void ble_connect_callback.*?\n}", ble, re.S).group(0)
disconnect = re.search(r"void ble_disconnect_callback.*?\n}", ble, re.S).group(0)
assert "inktag_telink_ble_connect();" in connect
assert "inktag_telink_ble_disconnect();" in disconnect
assert "ota_started = 0" not in disconnect

assert "void inktag_telink_ble_connect(void)" in adapter
assert "m_display_auto_refresh_hold = 1u;" in adapter
connect_fn = re.search(r"void inktag_telink_ble_connect\(void\).*?\n}", adapter, re.S).group(0)
assert "first_draw_pending = 0u;" in connect_fn
assert "force_refresh_flag = 0u;" in connect_fn
assert "uint8_t inktag_telink_auto_refresh_held(void)" in adapter
assert "uint8_t inktag_telink_auto_refresh_held(void);" in header
assert "if (!inktag_telink_auto_refresh_held() &&" in app
scheduler = re.search(r"if \(!inktag_telink_auto_refresh_held\(\) &&.*?\n    \}", app, re.S).group(0)
assert "first_draw_pending || force_refresh_flag" in scheduler
assert "inktag_telink_static_display_active()" in scheduler

# Disconnect retains the page; only live clock/calendar modes resume their cadence.
disc = re.search(r"void inktag_telink_ble_disconnect\(void\).*?\n}", adapter, re.S).group(0)
assert "m_display_mode =" not in disc
assert "m_display_auto_refresh_hold = 0" not in disc
assert "m_display_auto_refresh_hold = (uint8_t)(" in disc
assert "m_display_mode != INKTAG_DISPLAY_MODE_CLOCK &&" in disc
assert "m_display_mode != INKTAG_DISPLAY_MODE_CALENDAR" in disc
assert "last_draw_unix =" not in disc
assert "first_draw_pending = 0u;" in disc
assert "force_refresh_flag = 0u;" in disc
assert "force_refresh_flag = 1" not in disc

# Time sync changes only the software clock/settings; it does not request an EPD redraw.
time_case = re.search(r"case INKTAG_CMD_SET_TIME:.*?break;", adapter, re.S).group(0)
assert "set_time(local);" in time_case and "save_settings_to_flash();" in time_case
assert "force_refresh_flag" not in time_case
assert "EPD_420_refresh_start" not in time_case

# Auto default CLOCK/CALENDAR requests in the reconnect grace window are no-op
# display-wise but still complete the V2 transaction. Later manual selection
# exits hold and may render normally.
assert "INKTAG_CONNECT_MODE_GUARD_US (10u * CLOCK_SYS_CLOCK_1S)" in adapter
# These variables must survive DEEPSLEEP_MODE_RET_SRAM_LOW32K. Plain static
# data can be lost on retention wake, making the auto-clock timer re-arm.
assert "static RAM uint8_t m_display_mode = INKTAG_DISPLAY_MODE_CLOCK;" in adapter
assert "static RAM volatile uint8_t m_display_auto_refresh_hold = 0u;" in adapter
assert "static RAM volatile uint8_t m_connect_mode_guard_armed = 0u;" in adapter
assert "static RAM volatile uint32_t m_connect_mode_guard_deadline = 0u;" in adapter
sdk_compiler_path = root.parent / "tlsr8359" / "firmware" / "components" / "drivers" / "8258" / "compiler.h"
ble_source_path = root.parent / "tlsr8359" / "firmware" / "src" / "ble.c"
if sdk_compiler_path.is_file():
    sdk_compiler = sdk_compiler_path.read_text(encoding="utf-8")
    ble_source = ble_source_path.read_text(encoding="utf-8")
    assert re.search(r'#define\s+_attribute_data_retention_\s+_attribute_session_\("\.retention_data"\)', sdk_compiler)
    assert "blc_pm_setDeepsleepRetentionType(DEEPSLEEP_MODE_RET_SRAM_LOW32K);" in ble_source
else:
    print("[SKIP] Telink SDK retention macro check (SDK is excluded from this public tree)")
assert "inktag_send_event(INKTAG_EVENT_COMPLETE" in adapter
assert "m_display_auto_refresh_hold = 0u;" in adapter

overlay = (root / "apply_overlay.py").read_text(encoding="utf-8")
assert "if (!inktag_telink_auto_refresh_held() &&" in overlay
assert "legacy_previous_new_timer" in overlay
print("BOWTZ BLE reconnect display-hold / retention / scheduler source checks: PASS")
