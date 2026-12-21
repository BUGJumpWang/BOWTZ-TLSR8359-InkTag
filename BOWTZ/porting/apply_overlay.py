#!/usr/bin/env python3
"""Apply the staged InkTag App V2 transport port to the BOWTZ v1.1.1 tree.

The script is intentionally conservative: it requires known source anchors,
backs up every edited source file once, and does not replace the tested panel
driver, legacy flash settings, or legacy OTA implementation.
"""
from __future__ import annotations

import argparse
import re
import shutil
from pathlib import Path

UPSTREAM = Path("upstream/ink-tag-nrf52811/firmware/common")
COPY_MAP = {
    "inktag_gatt.h": "inktag_gatt.h",
    "inktag_telink_ble.h": "inktag_telink_ble.h",
    "inktag_telink_ble.c": "inktag_telink_ble.c",
    "inktag_bowtz_plane.h": "inktag_bowtz_plane.h",
    "inktag_diag_config.h": "inktag_diag_config.h",
    "inktag_display_completion.h": "inktag_display_completion.h",
    "inktag_display_completion.c": "inktag_display_completion.c",
    "bowtz_led_pins.h": "bowtz_led_pins.h",
    "bowtz_rgb_led.h": "bowtz_rgb_led.h",
    "bowtz_rgb_led.c": "bowtz_rgb_led.c",
    "epd_calendar.h": "epd_calendar.h",
    "epd_calendar.c": "epd_calendar.c",
    "ble.h": "ble.h",
    "battery.h": "battery.h",
    "battery.c": "battery.c",
    "reference_ui.h": "reference_ui.h",
    "reference_ui.c": "reference_ui.c",
    "reference_ui_font.h": "reference_ui_font.h",
    "reference_calendar.h": "reference_calendar.h",
    "reference_calendar.c": "reference_calendar.c",
    "reference_calendar_data.h": "reference_calendar_data.h",
    "inktag_protocol_v2.h": f"{UPSTREAM}/epd/inktag_protocol_v2.h",
    "inktag_epd_screen.h": f"{UPSTREAM}/epd/inktag_epd_screen.h",
    "inktag_protocol_core.h": f"{UPSTREAM}/protocol/inktag_protocol_core.h",
    "inktag_protocol_core.c": f"{UPSTREAM}/protocol/inktag_protocol_core.c",
    "inktag_release_v1.h": f"{UPSTREAM}/protocol/inktag_release_v1.h",
    "inktag_packbits.h": f"{UPSTREAM}/protocol/inktag_packbits.h",
    "inktag_packbits.c": f"{UPSTREAM}/protocol/inktag_packbits.c",
    "inktag_ble_identity.h": f"{UPSTREAM}/ble/inktag_ble_identity.h",
    "inktag_ble_identity.c": f"{UPSTREAM}/ble/inktag_ble_identity.c",
    "flash.c": "flash.c",
    "flash.h": "flash.h",
}
OBJECTS = (
    "$(OUT_PATH)/inktag_protocol_core.o",
    "$(OUT_PATH)/inktag_packbits.o",
    "$(OUT_PATH)/inktag_ble_identity.o",
    "$(OUT_PATH)/inktag_telink_ble.o",
    "$(OUT_PATH)/inktag_display_completion.o",
    "$(OUT_PATH)/bowtz_rgb_led.o",
    "$(OUT_PATH)/epd_calendar.o",
    "$(OUT_PATH)/reference_ui.o",
    "$(OUT_PATH)/reference_calendar.o",
    "$(OUT_PATH)/battery.o",
)


def locate_src(root: Path) -> Path:
    candidates = (
        root / "BOWTZ" / "tlsr8359" / "firmware" / "src",
        root / "tlsr8359" / "firmware" / "src",
    )
    for item in candidates:
        if (item / "project.mk").is_file() and (item / "app.c").is_file():
            return item
    raise FileNotFoundError(
        "Cannot locate BOWTZ/tlsr8359/firmware/src (need the complete v1.1.1 TLSR source tree)"
    )


def backup_once(path: Path) -> None:
    backup = path.with_suffix(path.suffix + ".inktag-backup")
    if not backup.exists():
        shutil.copy2(path, backup)


def write_if_changed(path: Path, content: str, dry_run: bool) -> None:
    if path.read_text(encoding="utf-8") == content:
        return
    if not dry_run:
        backup_once(path)
        path.write_text(content, encoding="utf-8")


def patch_project_mk(path: Path, dry_run: bool) -> None:
    lines = path.read_text(encoding="utf-8").splitlines()
    lines = [line for line in lines if "inktag_v2_codec.o" not in line]
    present = set(line.strip().rstrip("\\").strip() for line in lines)
    missing = [obj for obj in OBJECTS if obj not in present]
    if not missing:
        return
    anchor = next((i for i, line in enumerate(lines)
                   if "$(OUT_PATH)/main.o" in line), None)
    if anchor is None:
        raise RuntimeError("project.mk has no $(OUT_PATH)/main.o object anchor")
    slash = chr(92)
    # The last object before main.o must continue the OBJS list.
    previous = anchor - 1
    while previous >= 0 and not lines[previous].strip():
        previous -= 1
    if previous >= 0 and not lines[previous].rstrip().endswith(slash):
        lines[previous] = lines[previous].rstrip() + " " + slash
    lines[anchor:anchor] = [obj + " " + slash for obj in missing]
    write_if_changed(path, "\n".join(lines) + "\n", dry_run)


def patch_app(path: Path, dry_run: bool) -> None:
    text = path.read_text(encoding="utf-8")
    newline = "\n"
    for header in ('#include "battery.h"', '#include "bowtz_rgb_led.h"', '#include "inktag_telink_ble.h"', '#include "inktag_diag_config.h"', '#include "epd_calendar.h"'):
        if header not in text:
            anchor = '#include "time.h"'
            if anchor not in text:
                raise RuntimeError("app.c include anchor #include \"time.h\" not found")
            text = text.replace(anchor, anchor + newline + header, 1)
    led_call = "    bowtz_rgb_led_init();"
    if led_call not in text:
        anchor = "    init_flash();"
        if anchor not in text:
            raise RuntimeError("app.c init_flash() anchor not found")
        text = text.replace(anchor, anchor + newline + led_call, 1)

    if "    battery_init();" not in text:
        text = text.replace(led_call, led_call + newline + "    battery_init();", 1)
    if "    ble_update_telemetry();" not in text:
        text = text.replace("    init_ble();", "    init_ble();" + newline + "    ble_update_telemetry();", 1)
    poll_call = "    if (!inktag_telink_led_output_active() && battery_poll(now))"
    if poll_call not in text and "    now = get_time();" in text:
        text = text.replace("    now = get_time();", "    now = get_time();" + newline + poll_call + " {" + newline + "        ble_update_telemetry();" + newline + "        if (inktag_telink_calendar_active() && !inktag_telink_auto_refresh_held())" + newline + "            force_refresh_flag = 1u;" + newline + "    }", 1)

    # Keep the CPU awake while a manual LED test or short status pulse is in
    # progress. Otherwise BLE power management may enter retention, where
    # gpio_init() resets the pins before the indication can be observed.
    pm_anchor = "    blt_pm_proc();"
    pm_guard = (
        "    if (inktag_telink_led_output_active())" + newline +
        "    {" + newline +
        "        bls_pm_setSuspendMask(SUSPEND_DISABLE);" + newline +
        "        return;" + newline +
        "    }" + newline +
        pm_anchor
    )
    if pm_guard not in text:
        if pm_anchor not in text:
            raise RuntimeError("app.c blt_pm_proc() power-management anchor not found")
        text = text.replace(pm_anchor, pm_guard, 1)

    process_call = "    inktag_telink_ble_process();"
    ble_anchor = "    blt_sdk_main_loop();"
    ble_runtime_block = (
        "#if !INKTAG_DIAG_DISABLE_BLE_RUNTIME" + newline +
        ble_anchor + newline +
        process_call + newline +
        "#else" + newline +
        "    /* Diagnostic only: BLE scheduler and InkTag adapter are paused. */" + newline +
        "#endif"
    )
    if ble_runtime_block not in text:
        if ble_anchor + newline + process_call in text:
            text = text.replace(ble_anchor + newline + process_call,
                                ble_runtime_block, 1)
        elif process_call not in text and ble_anchor in text:
            text = text.replace(ble_anchor, ble_runtime_block, 1)
        elif ("if (ble_get_ota_started())" in text and
              ble_anchor in text and process_call in text):
            # OTA-ready build trees already wrap the BLE scheduler with an
            # OTA receive guard. Preserve that stronger block as-is.
            pass
        else:
            raise RuntimeError("app.c BLE runtime call pair not found or has unexpected shape")

    old_timer = """if (first_draw_pending || force_refresh_flag ||
        ((now - last_draw_unix) >= interval_sec))"""
    legacy_timer = """if (first_draw_pending || force_refresh_flag ||
        (!inktag_telink_static_display_active() &&
         ((now - last_draw_unix) >= interval_sec)))"""
    text = text.replace("(now / interval_sec != last_draw_unix / interval_sec)",
                        "((now - last_draw_unix) >= interval_sec)")
    new_timer = """if (!inktag_telink_auto_refresh_held() &&
        (first_draw_pending || force_refresh_flag ||
         (!inktag_telink_static_display_active() &&
          (inktag_telink_calendar_active() ?
           (now / 86400u != last_draw_unix / 86400u) :
           ((now - last_draw_unix) >= interval_sec)))))"""
    previous_new_timer = """if (first_draw_pending || force_refresh_flag ||
        (!inktag_telink_auto_refresh_held() &&
         !inktag_telink_static_display_active() &&
         (inktag_telink_calendar_active() ?
          (now / 86400u != last_draw_unix / 86400u) :
          ((now - last_draw_unix) >= interval_sec))))"""
    legacy_previous_new_timer = """if (first_draw_pending || force_refresh_flag ||
        (!inktag_telink_static_display_active() &&
         (inktag_telink_calendar_active() ?
          (now / 86400u != last_draw_unix / 86400u) :
          ((now - last_draw_unix) >= interval_sec))))"""
    if new_timer not in text:
        if previous_new_timer in text:
            text = text.replace(previous_new_timer, new_timer, 1)
        elif legacy_previous_new_timer in text:
            text = text.replace(legacy_previous_new_timer, new_timer, 1)
        elif legacy_timer in text:
            text = text.replace(legacy_timer, new_timer, 1)
        elif old_timer in text:
            text = text.replace(old_timer, new_timer, 1)
        else:
            raise RuntimeError("app.c periodic refresh condition not found")
    old_draw = "        epd_display(now, ble_get_connected(), 0, 0);"
    new_draw = """        if (inktag_telink_calendar_active())
            epd_calendar_display(now, ble_get_connected(), inktag_telink_week_start());
        else
            epd_display(now, ble_get_connected(), 0, 0);"""
    if new_draw not in text:
        if old_draw not in text:
            raise RuntimeError("app.c epd_display() call not found")
        text = text.replace(old_draw, new_draw, 1)
    text = text.replace("((now - last_draw_unix) >= interval_sec)",
                        "(now / interval_sec != last_draw_unix / interval_sec)")
    write_if_changed(path, text, dry_run)


def patch_app_config(path: Path, dry_run: bool) -> None:
    text = path.read_text(encoding="utf-8")
    start = text.find("\tEPD_BLE_PS_H,")
    end_marker = "EPD_BLE_CMD_OUT_DESC_H,"
    if start < 0:
        # Already patched; verify that the complete handle sequence exists.
        needed = ("EPD_BLE_CMD_OUT_CCC_H", "EPD_BLE_VER_CD_H", "EPD_BLE_VER_DP_H")
        if all(name in text for name in needed):
            return
        raise RuntimeError("app_config.h EPD_BLE handle block not found")
    end = text.find(end_marker, start)
    if end < 0:
        # The new sequence intentionally retains EPD_BLE_PS_H but removes
        # the old descriptor handle. Accept only the complete patched sequence.
        needed = ("EPD_BLE_CMD_OUT_CCC_H", "EPD_BLE_VER_CD_H", "EPD_BLE_VER_DP_H")
        if all(text.find(name, start) >= 0 for name in needed):
            return
        raise RuntimeError("app_config.h EPD_BLE_CMD_OUT_DESC_H anchor not found")
    end = text.find("\n", end)
    if end < 0:
        raise RuntimeError("app_config.h EPD_BLE handle block is truncated")
    replacement = (
        "\tEPD_BLE_PS_H,\n"
        "\tEPD_BLE_CMD_OUT_CD_H,\n"
        "\tEPD_BLE_CMD_OUT_DP_H,\n"
        "\tEPD_BLE_CMD_OUT_CCC_H,\n"
        "\tEPD_BLE_VER_CD_H,\n"
        "\tEPD_BLE_VER_DP_H,"
    )
    text = text[:start] + replacement + text[end:]
    write_if_changed(path, text, dry_run)


def patch_app_att(path: Path, dry_run: bool) -> None:
    text = path.read_text(encoding="utf-8")
    if '#include "inktag_telink_ble.h"' not in text:
        anchor = '#include "ble.h"'
        if anchor not in text:
            raise RuntimeError("app_att.c include anchor #include \"ble.h\" not found")
        text = text.replace(anchor, anchor + '\n#include "inktag_telink_ble.h"', 1)

    if '#include "battery.h"' not in text:
        text = text.replace('#include "ble.h"', '#include "ble.h"\n#include "battery.h"', 1)
    text = text.replace("0x2A1F", "0x2A6E")
    text = text.replace("RAM u8 my_batVal[1] \t= {100};", "RAM u8 my_batVal[1] \t= {BATTERY_PERCENT_UNKNOWN};")
    text = text.replace("RAM u8 my_tempVal[2] \t= {0};", "RAM u8 my_tempVal[2] \t= {0x00, 0x80};")
    if "void ble_update_telemetry(void)" not in text:
        text += r'''
/* Keep readable values current even when notifications are not subscribed. */
void ble_update_telemetry(void)
{
    const battery_reading_t *reading = battery_get_reading();
    uint16_t temperature = (uint16_t)reading->temperature_centi_c;
    uint8_t temp_changed = (uint8_t)(my_tempVal[0] != (uint8_t)temperature ||
                                   my_tempVal[1] != (uint8_t)(temperature >> 8));
    uint8_t battery_changed = (uint8_t)(my_batVal[0] != reading->percent);
    my_tempVal[0] = (uint8_t)temperature;
    my_tempVal[1] = (uint8_t)(temperature >> 8);
    my_batVal[0] = reading->percent;
    if (!ble_get_connected()) return;
    if (temp_changed && (tempValueInCCC[0] & 1u))
        ble_send_temp(reading->temperature_centi_c);
    if (battery_changed && (batteryValueInCCC[0] & 1u))
        ble_send_battery(reading->percent);
}
'''

    # The legacy BOWTZ EPD service remains in the ATT table alongside InkTag V2.
    # Replacing the declaration block must therefore retain its original 128-bit UUID.
    legacy_uuid = (
        "#ifndef EPD_BLE_CHAR_UUID\n"
        "#define EPD_BLE_CHAR_UUID 0xfe, 0x82, 0xea, 0x56, 0x53, 0xe6, 0x41, 0x89, "
        "0xa7, 0xf3, 0x64, 0x62, 0x63, 0x60, 0x64, 0x4b\n"
        "#endif"
    )
    # The original BOWTZ source defines EPD_BLE_CHAR_UUID inside the legacy
    # declaration block that is replaced below. Checking the whole file here
    # is insufficient: that definition would be deleted with the block. Make
    # sure a definition exists BEFORE the block, or anywhere in an already
    # overlaid file where the legacy marker no longer exists.
    legacy_marker = text.find("// EPD_BLE Char.")
    macro_scope = text if legacy_marker < 0 else text[:legacy_marker]
    if not re.search(r"(?m)^\s*#\s*define\s+EPD_BLE_CHAR_UUID\b", macro_scope):
        include_anchor = '#include "inktag_telink_ble.h"'
        if include_anchor not in text:
            raise RuntimeError("app_att.c InkTag include anchor not found")
        text = text.replace(include_anchor, include_anchor + "\n\n" + legacy_uuid, 1)

    text = text.replace(
        "static const u8 my_devName[] = {'B','O','W','T','Z'};",
        "extern u8 inktag_device_name_plain[14];",
    )
    text = text.replace(
        "sizeof(my_devName), (u8*)(&my_devNameUUID), (u8*)(my_devName)",
        "sizeof(inktag_device_name_plain) - 1u, (u8*)(&my_devNameUUID), (u8*)(inktag_device_name_plain)",
    )

    if "my_EPD_BLEVersionUUID" in text and "InkTag App V2" in text:
        # Repair an already-applied overlay too: previous builds used uuidLen=16
        # for the Primary Service attribute, but its type UUID (0x2800) is 2 bytes.
        old_service_row = "{6,ATT_PERMISSIONS_READ,16,16,(u8*)(&my_primaryServiceUUID),(u8*)(&my_EPD_BLE_ServiceUUID),0},"
        new_service_row = "{6,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID),(u8*)(&my_EPD_BLE_ServiceUUID),0},"
        if old_service_row in text:
            text = text.replace(old_service_row, new_service_row, 1)
        elif new_service_row not in text:
            raise RuntimeError("InkTag Primary Service ATT declaration not found or has unexpected shape")
        write_if_changed(path, text, dry_run)
        return

    decl_start = text.find("// EPD_BLE Char.")
    decl_end = text.find("// Include attribute (Battery service)", decl_start)
    if decl_start < 0 or decl_end < 0:
        raise RuntimeError("app_att.c EPD_BLE declaration block not found")
    declarations = r'''// InkTag App V2 service and characteristics (UUID bytes are little-endian).
static const u8 my_EPD_BLEUUID[16] = {
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x02,0x00,0x75,0x62
};
static const u8 my_EPD_BLE_ServiceUUID[16] = {
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x01,0x00,0x75,0x62
};
static const u8 my_EPD_BLEVersionUUID[16] = {
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x03,0x00,0x75,0x62
};
static u8 my_EPD_BLE_Data[247];
u8 my_EPD_BLE_CCC[2] = {0u, 0u};
static const u8 my_EPD_BLE_VersionValue[4] = {0x10u, FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH};
static const u8 my_EPD_BLECmdCharVal[19] = {
    CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RSP | CHAR_PROP_NOTIFY,
    U16_LO(EPD_BLE_CMD_OUT_DP_H), U16_HI(EPD_BLE_CMD_OUT_DP_H),
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x02,0x00,0x75,0x62
};
static const u8 my_EPD_BLEVersionCharVal[19] = {
    CHAR_PROP_READ,
    U16_LO(EPD_BLE_VER_DP_H), U16_HI(EPD_BLE_VER_DP_H),
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x03,0x00,0x75,0x62
};

'''
    text = text[:decl_start] + declarations + text[decl_end:]

    attr_start = text.find("////////////////////////////////////// EPD_BLE")
    if attr_start < 0:
        raise RuntimeError("app_att.c EPD_BLE attribute block not found")
    attr_end = text.find("\n};", attr_start)
    if attr_end < 0:
        raise RuntimeError("app_att.c attribute table terminator not found")
    attrs = r'''////////////////////////////////////// InkTag App V2 ////////////////////////////////////////////////
        /* uuidLen is the UUID length of the attribute type (0x2800 = 2 bytes);
     * attrLen is the value length (the custom service UUID = 16 bytes).
     */
    {6,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID),(u8*)(&my_EPD_BLE_ServiceUUID),0},
    {0,ATT_PERMISSIONS_READ,2,sizeof(my_EPD_BLECmdCharVal),(u8*)(&my_characterUUID),(u8*)(my_EPD_BLECmdCharVal),0},
    {0,ATT_PERMISSIONS_WRITE,16,sizeof(my_EPD_BLE_Data),(u8*)(&my_EPD_BLEUUID),(u8*)(my_EPD_BLE_Data),(att_readwrite_callback_t)&inktag_telink_ble_write},
    {0,ATT_PERMISSIONS_RDWR,2,sizeof(my_EPD_BLE_CCC),(u8*)(&clientCharacterCfgUUID),(u8*)(my_EPD_BLE_CCC),0},
    {0,ATT_PERMISSIONS_READ,2,sizeof(my_EPD_BLEVersionCharVal),(u8*)(&my_characterUUID),(u8*)(my_EPD_BLEVersionCharVal),0},
    {0,ATT_PERMISSIONS_READ,16,sizeof(my_EPD_BLE_VersionValue),(u8*)(&my_EPD_BLEVersionUUID),(u8*)(my_EPD_BLE_VersionValue),0},'''
    text = text[:attr_start] + attrs + text[attr_end:]
    write_if_changed(path, text, dry_run)


def patch_ble(path: Path, dry_run: bool) -> None:
    text = path.read_text(encoding="utf-8")
    if '#include "inktag_telink_ble.h"' not in text:
        anchor = '#include "flash.h"'
        if anchor not in text:
            raise RuntimeError("ble.c include anchor #include \"flash.h\" not found")
        text = text.replace(anchor, anchor + '\n#include "inktag_telink_ble.h"', 1)

    array_start = text.find("RAM uint8_t inktag_device_name_plain[14] =")
    if array_start < 0:
        array_start = text.find("RAM uint8_t ble_name[] =")
    if array_start >= 0:
        # On a second pass the generated plain-name buffer sits immediately
        # before ble_name; include it in the replacement to avoid duplicating
        # the declaration on every overlay application.
        generated_name_start = text.rfind(
            "RAM uint8_t inktag_device_name_plain[14] =", 0, array_start
        )
        if generated_name_start >= 0:
            array_start = generated_name_start
    array_end_marker = "RAM uint8_t mac_public[6];"
    array_end = text.find(array_end_marker, array_start)
    if array_start < 0 or array_end < 0:
        raise RuntimeError("ble.c BLE advertising arrays not found")
    arrays = r'''RAM uint8_t inktag_device_name_plain[14] = "IKT_TL_000000";
RAM uint8_t ble_name[] = {14, 0x09, 'I','K','T','_','T','L','_','0','0','0','0','0','0'};
RAM uint8_t advertising_data[] = {
    2, 0x01, 0x06,
    14, 0x09, 'I','K','T','_','T','L','_','0','0','0','0','0','0',
    5, 0xFF, 0xF7, 0x04, 0x02, 0x03
};
RAM uint8_t inktag_scan_rsp[] = {
    17, 0x07,
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x01,0x00,0x75,0x62
};
'''
    text = text[:array_start] + arrays + text[array_end:]

    # The SDK default CFG_ADR_MAC is 0x76000, inside the BOWTZ OTA-cleared
    # alternate bank (0x40000..0x77fff). Persist one public MAC in the unused
    # part of the protected settings sector instead.
    mac_init_pattern = re.compile(
        r"(?m)^(?P<indent>[ \t]*)uint8_t mac_random_static\[6\];\r?\n"
        r"(?P=indent)blc_initMacAddress\(CFG_ADR_MAC,\s*mac_public,\s*mac_random_static\);"
    )
    if "bowtz_ble_identity_load(mac_public)" not in text:
        mac_init = mac_init_pattern.search(text)
        if mac_init:
            indent = mac_init.group("indent")
            mac_lines = [
                indent + "uint8_t generated[3];",
                indent + "if (!bowtz_ble_identity_load(mac_public))",
                indent + "{",
                indent + "    generateRandomNum(3, generated);",
                indent + "    mac_public[0]=generated[0];",
                indent + "    mac_public[1]=generated[1];",
                indent + "    mac_public[2]=generated[2];",
                indent + "    mac_public[3]=0x38u;",
                indent + "    mac_public[4]=0xc1u;",
                indent + "    mac_public[5]=0xa4u;",
                indent + "    if (!bowtz_ble_identity_store(mac_public))",
                indent + '        printf("BLE identity Flash write failed\\r\\n");',
                indent + "}",
            ]
            text = text[:mac_init.start()] + "\n".join(mac_lines) + text[mac_init.end():]
        elif "blc_initMacAddress(CFG_ADR_MAC, mac_public, mac_random_static);" in text:
            raise RuntimeError("ble.c MAC initialization block has an unexpected shape")

    # Attach lifecycle hooks to callbacks, not state declarations. Keep this
    # patch idempotent for both clean v1.1.1 and previously overlaid trees.
    disconnect_cb = re.search(
        r"((?:_attribute_ram_code_\s+)?void\s+ble_disconnect_callback\s*\([^)]*\)\s*\{)(.*?)(\n\})",
        text, re.S)
    if not disconnect_cb:
        raise RuntimeError("ble.c disconnect callback not found")
    disconnect_body = disconnect_cb.group(2)
    if "inktag_telink_ble_disconnect();" not in disconnect_body:
        if "ble_connected = 0;" not in disconnect_body:
            raise RuntimeError("ble.c disconnect callback has no ble_connected = 0 anchor")
        disconnect_body = disconnect_body.replace(
            "ble_connected = 0;",
            "ble_connected = 0;\n\tinktag_telink_ble_disconnect();", 1)
        text = text[:disconnect_cb.start(2)] + disconnect_body + text[disconnect_cb.end(2):]

    connect_cb = re.search(
        r"((?:_attribute_ram_code_\s+)?void\s+ble_connect_callback\s*\([^)]*\)\s*\{)(.*?)(\n\})",
        text, re.S)
    if not connect_cb:
        raise RuntimeError("ble.c connect callback not found")
    connect_body = connect_cb.group(2)
    if "inktag_telink_ble_connect();" not in connect_body:
        if "ble_connected = 1;" in connect_body:
            connect_body = connect_body.replace(
                "ble_connected = 1;",
                "ble_connected = 1;\n\tinktag_telink_ble_connect();", 1)
        elif "ble_set_connection_speed(" in connect_body:
            connect_body = connect_body.replace(
                "ble_set_connection_speed(",
                "inktag_telink_ble_connect();\n\tble_set_connection_speed(", 1)
        else:
            raise RuntimeError("ble.c connect callback has no safe lifecycle insertion anchor")
        text = text[:connect_cb.start(2)] + connect_body + text[connect_cb.end(2):]

    text = text.replace("ble_set_connection_speed(200);",
                        "ble_set_connection_speed(12);", 1)

    name_code = r'''// InkTag TLSR discovery name: IKT_TL_ plus the last three MAC bytes.
    const char *hex_ascii = "0123456789ABCDEF";
    inktag_device_name_plain[7] = hex_ascii[mac_public[2] >> 4];
    inktag_device_name_plain[8] = hex_ascii[mac_public[2] & 0x0f];
    inktag_device_name_plain[9] = hex_ascii[mac_public[1] >> 4];
    inktag_device_name_plain[10] = hex_ascii[mac_public[1] & 0x0f];
    inktag_device_name_plain[11] = hex_ascii[mac_public[0] >> 4];
    inktag_device_name_plain[12] = hex_ascii[mac_public[0] & 0x0f];
    memcpy(&ble_name[2], inktag_device_name_plain, 13u);
    memcpy(&advertising_data[5], inktag_device_name_plain, 13u);

    '''
    if "InkTag TLSR discovery name:" not in text:
        name_start = text.find("// Set the BLE Name to the last three MACs")
        name_end = text.find("////// Controller Initialization", name_start)
        if name_start < 0 or name_end < 0:
            raise RuntimeError("ble.c BLE name initialization block not found")
        text = text[:name_start] + name_code + text[name_end:]

    old_adv = "bls_ll_setScanRspData((uint8_t *)ble_name, sizeof(ble_name));"
    new_adv = ("bls_ll_setAdvData((uint8_t *)advertising_data, sizeof(advertising_data));\n"
               "\tbls_ll_setScanRspData((uint8_t *)inktag_scan_rsp, sizeof(inktag_scan_rsp));")
    if old_adv in text:
        text = text.replace(old_adv, new_adv, 1)
    elif "bls_ll_setScanRspData((uint8_t *)inktag_scan_rsp" not in text:
        raise RuntimeError("ble.c scan-response setup anchor not found")

    set_adv_start = text.find("_attribute_ram_code_ void set_adv_data(")
    set_adv_end = text.find("_attribute_ram_code_ void ble_send_temp(", set_adv_start)
    if set_adv_start >= 0 and set_adv_end >= 0:
        text = text[:set_adv_start] + r'''_attribute_ram_code_ void set_adv_data(int16_t temp, uint8_t battery_level, uint16_t battery_mv)
{
    /* Preserve the fixed InkTag discovery marker. Telemetry is available
     * through GET_STATUS and the standard GATT characteristics.
     */
    (void)temp;
    (void)battery_level;
    (void)battery_mv;
}

''' + text[set_adv_end:]
    write_if_changed(path, text, dry_run)



def patch_epd_driver(header_path: Path, driver_path: Path, dry_run: bool) -> None:
    header = header_path.read_text(encoding="utf-8")
    if "void EPD_420_refresh_start(void);" not in header:
        anchor = "void EPD_420_refresh(void);"
        if anchor not in header:
            raise RuntimeError("epd.h EPD_420_refresh declaration not found")
        header = header.replace(anchor,
            "void EPD_420_refresh_start(void);\n" + anchor, 1)
        write_if_changed(header_path, header, dry_run)

    driver = driver_path.read_text(encoding="utf-8")
    if "void EPD_420_refresh_start(void)" in driver:
        return
    old = """void EPD_420_refresh(void)
{
    EPD_WriteCmd(0x22);
    EPD_WriteData(0xF7);
    EPD_WriteCmd(0x20);
    epd_wait_idle(30000);
}"""
    new = """void EPD_420_refresh_start(void)
{
    EPD_WriteCmd(0x22);
    EPD_WriteData(0xF7);
    EPD_WriteCmd(0x20);
}

void EPD_420_refresh(void)
{
    EPD_420_refresh_start();
    epd_wait_idle(30000);
}"""
    if old not in driver:
        raise RuntimeError("epd_uc8176.c blocking refresh implementation not found")
    driver = driver.replace(old, new, 1)
    write_if_changed(driver_path, driver, dry_run)



BASELINE_RESTORE_FILES = (
    "flash.c",
    "flash.h",
    "app.c",
    "app_config.h",
    "app_att.c",
    "ble.c",
    "epd.h",
    "epd_uc8176.c",
)
PORT_OBJECT_BASENAMES = {Path(obj).name for obj in OBJECTS}
OVERLAY_SIGNATURES = {
    "app.c": ("inktag_telink_ble_process", "inktag_telink_ble.h", "bowtz_rgb_led_init"),
    "app_config.h": ("EPD_BLE_CMD_OUT_CCC_H", "EPD_BLE_VER_DP_H"),
    "app_att.c": ("my_EPD_BLEVersionUUID", "InkTag App V2", "inktag_telink_ble_write"),
    "ble.c": ("inktag_device_name_plain", "inktag_scan_rsp"),
    "epd.h": ("EPD_420_refresh_start",),
    "epd_uc8176.c": ("EPD_420_refresh_start",),
    "flash.c": ("bowtz_ble_identity_load", "BLE_IDENTITY_FLASH_ADDR"),
    "flash.h": ("bowtz_ble_identity_load",),
}


def config_enabled(path: Path, macro: str) -> bool:
    if not path.is_file():
        return False
    match = re.search(
        rf"^\s*#define\s+{re.escape(macro)}\s+([01])\s*$",
        path.read_text(encoding="utf-8"),
        flags=re.MULTILINE,
    )
    return bool(match and match.group(1) == "1")


def restore_baseline_files(src: Path, dry_run: bool) -> None:
    for name in BASELINE_RESTORE_FILES:
        target = src / name
        backup = target.with_suffix(target.suffix + ".inktag-backup")
        if not target.is_file():
            raise FileNotFoundError(f"Cannot restore baseline; missing source: {target}")
        if backup.is_file():
            if target.read_bytes() != backup.read_bytes():
                print(f"{'would restore' if dry_run else 'restoring'}: {target.name}")
                if not dry_run:
                    shutil.copy2(backup, target)
            else:
                print(f"already baseline: {target.name}")
            continue
        current = target.read_text(encoding="utf-8")
        signatures = OVERLAY_SIGNATURES[name]
        if any(signature in current for signature in signatures):
            raise RuntimeError(
                f"{target.name} contains InkTag overlay changes but its "
                f"{backup.name} baseline backup is missing; refusing an unsafe partial restore"
            )
        print(f"already baseline (no backup needed): {target.name}")


def remove_port_objects(project_path: Path, dry_run: bool) -> None:
    lines = project_path.read_text(encoding="utf-8").splitlines()
    kept = []
    removed = []
    for line in lines:
        stripped = line.strip().rstrip("\\").strip()
        basename = stripped.rsplit("/", 1)[-1]
        if basename in PORT_OBJECT_BASENAMES:
            removed.append(basename)
        else:
            kept.append(line)
    if removed:
        write_if_changed(project_path, "\n".join(kept) + "\n", dry_run)
    print("removed port objects: " + (", ".join(removed) if removed else "none found"))


def restore_v1_baseline(src: Path, dry_run: bool) -> None:
    restore_baseline_files(src, dry_run)
    remove_port_objects(src / "project.mk", dry_run)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, required=True,
                        help="Extracted v1.1.1 source folder containing BOWTZ/ or tlsr8359/")
    parser.add_argument("--dry-run", action="store_true",
                        help="Validate sources and patch anchors without writing")
    args = parser.parse_args()

    overlay = Path(__file__).resolve().parent
    src = locate_src(args.source_root.resolve())

    # The full baseline diagnostic deliberately does not copy or compile any
    # InkTag port source. Restore files from the one-time backups created by
    # the first overlay application and remove all port objects from project.mk.
    if config_enabled(overlay / "inktag_diag_config.h",
                      "INKTAG_DIAG_RESTORE_V1_BASELINE"):
        restore_v1_baseline(src, args.dry_run)
        print(("Would restore" if args.dry_run else "Restored") +
              " the original BOWTZ v1.1.1 display/BLE source path; "
              "no InkTag adapter objects will be linked.")
        return 0

    for target_name, overlay_name in COPY_MAP.items():
        source = overlay / overlay_name
        if not source.is_file():
            raise FileNotFoundError(f"Missing required port source: {source}")
        target = src / target_name
        if not args.dry_run:
            if target_name in BASELINE_RESTORE_FILES and target.is_file():
                backup_once(target)
            shutil.copy2(source, target)
        print(f"{'would copy' if args.dry_run else 'copied'}: {target}")

    patch_project_mk(src / "project.mk", args.dry_run)
    patch_app_config(src / "app_config.h", args.dry_run)
    patch_app_att(src / "app_att.c", args.dry_run)
    patch_ble(src / "ble.c", args.dry_run)
    patch_epd_driver(src / "epd.h", src / "epd_uc8176.c", args.dry_run)
    patch_app(src / "app.c", args.dry_run)

    print(("Dry-run validation" if args.dry_run else "InkTag App V2 BOWTZ overlay applied") +
          ". Direct BLE commands and streaming direct-frame transfer are integrated; "
          "resources, slideshow, OTA/Recovery, and semantic RGB color mapping remain pending.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
