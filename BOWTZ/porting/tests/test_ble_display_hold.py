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
assert "ble_connection_params_pending = 0u;" in disconnect

assert "ble_connection_params_pending = 1u;" in connect
assert "2000u*CLOCK_16M_SYS_TIMER_CLK_1MS" in ble
assert "bls_l2cap_requestConnParamUpdate(BOWTZ_CONN_MIN, BOWTZ_CONN_MAX, 0, BOWTZ_CONN_TIMEOUT);" in ble
assert "ble_connection_params_pending == 2u" in ble
assert "ble_note_handshake_complete(void)" in ble
assert connect.count("bls_l2cap_requestConnParamUpdate(") == 0
assert "inktag_telink_hello_pending()" in ble
assert "uint8_t inktag_telink_hello_pending(void);" in header
assert "void inktag_telink_ble_connect(void)" in adapter
assert "m_display_auto_refresh_hold = 1u;" in adapter
connect_fn = re.search(r"void inktag_telink_ble_connect\(void\).*?\n}", adapter, re.S).group(0)
assert "first_draw_pending = 0u;" in connect_fn
assert "force_refresh_flag = 0u;" in connect_fn
assert "uint8_t inktag_telink_auto_refresh_held(void)" in adapter
assert "uint8_t inktag_telink_auto_refresh_held(void);" in header
hold_fn = re.search(r"uint8_t inktag_telink_auto_refresh_held\(void\).*?\n}", adapter, re.S).group(0)
assert "m_display_mode == INKTAG_DISPLAY_MODE_CLOCK" in hold_fn
assert "m_display_mode == INKTAG_DISPLAY_MODE_CALENDAR" in hold_fn
assert "return 0u;" in hold_fn
scheduler = re.search(r"if \((?:!wzbz_compat_active\(\) && )?!inktag_telink_auto_refresh_held\(\) &&.*?\n    \}", app, re.S).group(0)
assert "first_draw_pending || force_refresh_flag" in scheduler
assert "bls_pm_setAppWakeupLowPower" not in app
assert "bls_pm_registerAppWakeupLowPowerCb" not in app
assert scheduler.index("bls_pm_setSuspendMask(SUSPEND_DISABLE);") < scheduler.index("epd_calendar_display(")
assert "inktag_telink_static_display_active()" in scheduler
assert "bowtz_ota_recovery_transfer_started();" in app
assert "bowtz_ota_recovery_process();" in app
assert "case INKTAG_CMD_SYSTEM_ACTION:" in adapter
assert "INKTAG_SYSTEM_ACTION_OTA_RECOVERY" in adapter
assert "request.payload[0]!=INKTAG_SYSTEM_ACTION_OTA_RECOVERY" in adapter
assert "case INKTAG_CMD_DISPLAY_ACTION:" in adapter
assert "else if (m_recovery_mode_active)" in adapter
assert "bowtz_ota_recovery_enter()" in adapter
assert "m_recovery_mode_active" in adapter
assert "bowtz_ota_recovery_enter()" in adapter
assert "epd_display_voltage_due(now)" in scheduler
assert "epd_display_device_info(now);" in scheduler
poll = app.split("if (!inktag_telink_led_output_active() && battery_poll(now))", 1)[1].split("#if", 1)[0].strip()
assert poll == "ble_update_telemetry();"

# Disconnect retains the page; only native UI modes resume their cadence.
disc = re.search(r"void inktag_telink_ble_disconnect\(void\).*?\n}", adapter, re.S).group(0)
assert not re.search(r"m_display_mode\s*=(?!=)", disc)
assert "m_display_auto_refresh_hold = 0" not in disc
assert "m_display_auto_refresh_hold = (uint8_t)(" in disc
assert "m_display_mode != INKTAG_DISPLAY_MODE_CLOCK &&" in disc
assert "m_display_mode != INKTAG_DISPLAY_MODE_CALENDAR &&" in disc
assert "m_display_mode != INKTAG_DISPLAY_MODE_DEVICE_INFO" in disc
assert "1u << INKTAG_DISPLAY_MODE_DEVICE_INFO" in adapter
assert "uint8_t inktag_telink_device_info_active(void);" in header
time_case = adapter.split("case INKTAG_CMD_SET_TIME:", 1)[1].split("case INKTAG_CMD_GET_SCREEN_PROFILE:", 1)[0]
assert "m_native_page_select_armed = 1u;" in time_case
assert "m_native_page_select_deadline = clock_time() +" in time_case
mode_case = adapter.split("case INKTAG_CMD_SET_DISPLAY_MODE:", 1)[1].split("case INKTAG_CMD_DISPLAY_ACTION:", 1)[0]
guard_fn = re.search(r"static uint8_t inktag_native_page_request_is_guarded\(.*?\n}", adapter, re.S).group(0)
assert "m_native_page_select_armed" in guard_fn
assert "requested_mode!=INKTAG_DISPLAY_MODE_DEVICE_INFO" in guard_fn
assert "!explicit_native_page" in guard_fn
assert "inktag_native_page_request_is_guarded(request.payload[0])" in mode_case
assert mode_case.count("m_native_page_select_armed = 0u;") >= 2
assert "request.payload[0] == INKTAG_DISPLAY_MODE_DEVICE_INFO ||" in mode_case
assert "inktag_arm_display_completion(request.opcode, request.transaction_id, 1u);" in mode_case
commit = re.search(r"static void inktag_transfer_commit\(.*?\n}", adapter, re.S).group(0)
assert "m_display_mode != INKTAG_DISPLAY_MODE_CLOCK" not in commit
assert "m_transfer.active" in hold_fn
assert "m_display_mode = INKTAG_DISPLAY_MODE_DIRECT_IMAGE;" in commit
assert "last_draw_unix =" not in disc
assert "first_draw_pending = 0u;" in disc
assert disc.count("first_draw_pending") == 1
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
assert "!inktag_telink_auto_refresh_held() &&" in overlay
assert "legacy_previous_new_timer" in overlay
print("BOWTZ BLE reconnect display-hold / retention / scheduler source checks: PASS")
