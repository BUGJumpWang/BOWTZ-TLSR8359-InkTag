#!/usr/bin/env python3
"""Apply the staged InkTag App V2 transport port to the BOWTZ v1.1.1 tree.

The script is intentionally conservative: it requires known source anchors,
backs up every edited source file once, preserves the tested panel driver and legacy
settings, and wraps the native Telink dual-bank OTA service for progress display.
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
    "inktag_ota_progress.h": "inktag_ota_progress.h",
    "inktag_ota_progress.c": "inktag_ota_progress.c",
    "inktag_ota_ui.h": "inktag_ota_ui.h",
    "inktag_ota_ui.c": "inktag_ota_ui.c",
    "wzbz_compat.h": "wzbz_compat.h",
    "wzbz_compat.c": "wzbz_compat.c",
    "wzbz_legacy_ota.h": "wzbz_legacy_ota.h",
    "wzbz_legacy_ota.c": "wzbz_legacy_ota.c",
    "wzbz_storage.h": "wzbz_storage.h",
    "wzbz_storage.c": "wzbz_storage.c",
    "wzbz_scene_ui.h": "wzbz_scene_ui.h",
    "wzbz_scene_ui.c": "wzbz_scene_ui.c",
    "bowtz_board.h": "bowtz_board.h",
    "bowtz_board.c": "bowtz_board.c",
    "bowtz_gallery_store.h": "bowtz_gallery_store.h",
    "bowtz_gallery_store.c": "bowtz_gallery_store.c",
    "inktag_gallery.h": "inktag_gallery.h",
    "inktag_gallery.c": "inktag_gallery.c",
    "inktag_gallery_hooks.inc": "inktag_gallery_hooks.inc",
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
    "epd.c": "epd.c",
    "epd.h": "epd.h",
    "epd_uc8176.c": "epd_uc8176.c",
    "reference_ui_font.h": "reference_ui_font.h",
    "ota_ui_font.h": "ota_ui_font.h",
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
    "ota.c": "ota.c",
    "ota.h": "ota.h",
    "time.c": "time.c",
}
OBJECTS = (
    "$(OUT_PATH)/inktag_protocol_core.o",
    "$(OUT_PATH)/inktag_packbits.o",
    "$(OUT_PATH)/inktag_ble_identity.o",
    "$(OUT_PATH)/inktag_telink_ble.o",
    "$(OUT_PATH)/inktag_display_completion.o",
    "$(OUT_PATH)/inktag_ota_progress.o",
    "$(OUT_PATH)/inktag_ota_ui.o",
    "$(OUT_PATH)/wzbz_compat.o",
    "$(OUT_PATH)/wzbz_legacy_ota.o",
    "$(OUT_PATH)/wzbz_storage.o",
    "$(OUT_PATH)/wzbz_scene_ui.o",
    "$(OUT_PATH)/bowtz_board.o",
    "$(OUT_PATH)/bowtz_gallery_store.o",
    "$(OUT_PATH)/inktag_gallery.o",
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
    source_lines = path.read_text(encoding="utf-8").splitlines()
    lines = []
    seen = set()
    for line in source_lines:
        if "inktag_v2_codec.o" in line:
            continue
        object_name = line.strip().rstrip("\\").strip()
        if object_name in OBJECTS:
            if object_name in seen:
                continue
            seen.add(object_name)
        lines.append(line)
    present = set(line.strip().rstrip("\\").strip() for line in lines)
    missing = [obj for obj in OBJECTS if obj not in present]
    if missing:
        anchor = next((i for i, line in enumerate(lines)
                       if "$(OUT_PATH)/main.o" in line), None)
        if anchor is None:
            raise RuntimeError("project.mk has no $(OUT_PATH)/main.o object anchor")
        slash = chr(92)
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
    for header in ('#include "battery.h"', '#include "bowtz_board.h"', '#include "bowtz_rgb_led.h"', '#include "inktag_telink_ble.h"', '#include "inktag_ota_ui.h"', '#include "wzbz_compat.h"', '#include "wzbz_legacy_ota.h"', '#include "inktag_diag_config.h"', '#include "epd_calendar.h"'):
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

    if "    bowtz_board_init();" not in text:
        text = text.replace(led_call, "    bowtz_board_init();" + newline + led_call, 1)
    if "    battery_init();" not in text:
        text = text.replace(led_call, led_call + newline + "    battery_init();", 1)
    if "    bowtz_ota_recovery_init();" not in text:
        text=text.replace("    init_flash();", "    init_flash();" + newline + "    bowtz_ota_recovery_init();", 1)
    if "    inktag_telink_ble_set_recovery_mode(bowtz_ota_recovery_active());" not in text:
        text=text.replace("    epd_init();", "    epd_init();" + newline + "    inktag_telink_ble_set_recovery_mode(bowtz_ota_recovery_active());" + newline + "    if (bowtz_ota_recovery_active()) inktag_ota_ui_recovery_start();", 1)
    no_compat = "#if !BOWTZ_ENABLE_WZBZ_WEBUI\n#define wzbz_compat_active() 0u\n#endif"
    if no_compat not in text:
        anchor = '#include "wzbz_legacy_ota.h"'
        text = text.replace(anchor, anchor + newline + no_compat, 1)
    if "    ble_update_telemetry();" not in text:
        text = text.replace("    init_ble();", "    init_ble();" + newline + "    ble_update_telemetry();", 1)
    if "    wzbz_compat_init();" not in text:
        anchor = "    ble_update_telemetry();"
        text = text.replace(anchor, anchor + "\n#if BOWTZ_ENABLE_WZBZ_WEBUI\n    wzbz_compat_init();\n#endif", 1)
    poll_call = "    if (!inktag_telink_led_output_active() && battery_poll(now))"
    new_poll = poll_call + "\n        ble_update_telemetry();"
    legacy_poll = poll_call + """ {
        ble_update_telemetry();
        if (!inktag_telink_static_display_active() && !inktag_telink_auto_refresh_held())
            force_refresh_flag = 1u;
    }"""
    text = text.replace(legacy_poll, new_poll, 1)
    text = text.replace(legacy_poll.replace("!inktag_telink_static_display_active()", "inktag_telink_calendar_active()"), new_poll, 1)
    if poll_call not in text and "    now = get_time();" in text:
        text = text.replace("    now = get_time();", "    now = get_time();" + newline + new_poll, 1)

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
    if "if (inktag_telink_led_output_active())" not in text:
        if pm_anchor not in text:
            raise RuntimeError("app.c blt_pm_proc() power-management anchor not found")
        text = text.replace(pm_anchor, pm_guard, 1)

    process_call = "    inktag_telink_ble_process();"
    ble_anchor = "    blt_sdk_main_loop();"
    ble_runtime_block = (
        "#if !INKTAG_DIAG_DISABLE_BLE_RUNTIME" + newline +
        ble_anchor + newline +
        "#if BOWTZ_ENABLE_WZBZ_WEBUI" + newline +
        "    wzbz_legacy_ota_process();" + newline +
        "    if (wzbz_legacy_ota_active())" + newline +
        "    {" + newline +
        "        if (epd_update_state) (void)epd_state_handler();" + newline +
        "        bls_pm_setSuspendMask(SUSPEND_DISABLE);" + newline +
        "        return;" + newline +
        "    }" + newline +
        "#endif" + newline +
        "    if (ble_get_ota_started())" + newline +
        "    {" + newline +
        "        (void)bowtz_ota_recovery_transfer_started();" + newline +
        "        (void)inktag_ota_ui_process(1u);" + newline +
        "        bls_pm_setSuspendMask(SUSPEND_DISABLE);" + newline +
        "        return;" + newline +
        "    }" + newline +
        "    (void)bowtz_ota_recovery_process();" + newline +
        "    if (inktag_ota_ui_process(0u))" + newline +
        "    {" + newline +
        "        bls_pm_setSuspendMask(SUSPEND_DISABLE);" + newline +
        "        return;" + newline +
        "    }" + newline +
        process_call + newline +
        "    if (bowtz_ota_recovery_process())" + newline +
        "    {" + newline +
        "        bls_pm_setSuspendMask(SUSPEND_DISABLE);" + newline +
        "        return;" + newline +
        "    }" + newline +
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
            if "inktag_ota_ui_process(1u)" not in text:
                text = text.replace("if (epd_update_state)\n            epd_state_handler();",
                                    "(void)inktag_ota_ui_process(1u);", 1)
            if "inktag_ota_ui_process(0u)" not in text:
                text = text.replace(process_call,
                    "    if (inktag_ota_ui_process(0u)) {\n"
                    "        bls_pm_setSuspendMask(SUSPEND_DISABLE);\n"
                    "        return;\n"
                    "    }\n" + process_call,1)
        else:
            raise RuntimeError("app.c BLE runtime call pair not found or has unexpected shape")

    old_timer = """if (first_draw_pending || force_refresh_flag ||
        ((now - last_draw_unix) >= interval_sec))"""
    legacy_timer = """if (first_draw_pending || force_refresh_flag ||
        (!inktag_telink_static_display_active() &&
         ((now - last_draw_unix) >= interval_sec)))"""
    text = text.replace("(now / interval_sec != last_draw_unix / interval_sec)",
                        "((now - last_draw_unix) >= interval_sec)")
    new_timer = """if (!wzbz_compat_active() && !inktag_telink_auto_refresh_held() &&
        (first_draw_pending || force_refresh_flag ||
         (!inktag_telink_static_display_active() &&
          (epd_display_voltage_due(now) ||
           (inktag_telink_calendar_active() ?
            (now / 86400u != last_draw_unix / 86400u) :
            (!inktag_telink_device_info_active() &&
             ((now - last_draw_unix) >= interval_sec)))))))"""
    previous_compat_timer = """if (!wzbz_compat_active() && !inktag_telink_auto_refresh_held() &&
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
        if previous_compat_timer in text:
            text = text.replace(previous_compat_timer, new_timer, 1)
        elif previous_new_timer in text:
            text = text.replace(previous_new_timer, new_timer, 1)
        elif legacy_previous_new_timer in text:
            text = text.replace(legacy_previous_new_timer, new_timer, 1)
        elif legacy_timer in text:
            text = text.replace(legacy_timer, new_timer, 1)
        elif old_timer in text:
            text = text.replace(old_timer, new_timer, 1)
        else:
            raise RuntimeError("app.c periodic refresh condition not found")
    if "wzbz_compat_process(now,ble_get_connected());" not in text:
        anchor = "    interval_sec = (settings.refresh_minutes ? settings.refresh_minutes : 1) * 60u;"
        if anchor not in text:
            anchor = "    if (!wzbz_compat_active() && !inktag_telink_auto_refresh_held() &&"
        if anchor not in text:
            anchor = "    if (first_draw_pending || force_refresh_flag ||"
        if anchor not in text:
            raise RuntimeError("app.c periodic refresh anchor not found")
        text = text.replace(anchor, "#if BOWTZ_ENABLE_WZBZ_WEBUI\n    wzbz_compat_process(now,ble_get_connected());\n#endif" + newline + anchor, 1)
    old_draw = "        epd_display(now, ble_get_connected(), 0, 0);"
    previous_draw = """        if (inktag_telink_calendar_active())
            epd_calendar_display(now, ble_get_connected(), inktag_telink_week_start());
        else
            epd_display(now, ble_get_connected(), 0, 0);"""
    new_draw = previous_draw.replace("        else\n", "        else if (inktag_telink_device_info_active())\n            epd_display_device_info(now);\n        else\n", 1)
    if new_draw not in text:
        if previous_draw in text:
            text = text.replace(previous_draw, new_draw, 1)
        elif old_draw in text:
            text = text.replace(old_draw, new_draw, 1)
        else:
            raise RuntimeError("app.c epd_display() call not found")
    text = text.replace("((now - last_draw_unix) >= interval_sec)",
                        "(now / interval_sec != last_draw_unix / interval_sec)")
    text = re.sub(r'(?m)^static RAM volatile uint8_t app_(?:wakeup_timer_armed|offline_wakeup_requested)=0u;\n', '', text)
    text = re.sub(r'(?ms)^(?:_attribute_ram_code_ |static )void app_(?:note_ble_connected|note_ble_disconnected|wakeup_low_power_callback|arm_native_page_wakeup)\([^)]*\)\s*\{.*?^\}\n\n?', '', text)
    text = text.replace("    bls_pm_registerAppWakeupLowPowerCb(app_wakeup_low_power_callback);\n", "")
    text = text.replace("    app_arm_native_page_wakeup();\n", "")
    text = re.sub(r'(?m)^        (?:cpu_set_gpio_wakeup\(EPD_BUSY, 1, 1\)|bls_pm_setWakeupSource\(PM_WAKEUP_PAD\));\n', '', text)
    draw_anchor = "        last_draw_unix = now;"
    awake = "        bls_pm_setSuspendMask(SUSPEND_DISABLE);"
    if draw_anchor + newline + awake not in text:
        text = text.replace(draw_anchor, draw_anchor + newline + awake, 1)
    quiesce = "        inktag_telink_gallery_quiesce();\n"
    if quiesce not in text:
        anchor = "        (void)bowtz_ota_recovery_transfer_started();"
        text = text.replace(anchor, quiesce + anchor, 1)
    gallery_poll = "    if (!wzbz_compat_active() && inktag_telink_gallery_process()) {\n        bls_pm_setSuspendMask(SUSPEND_DISABLE);\n        return;\n    }\n"
    if gallery_poll not in text:
        anchor = "    interval_sec = "
        text = text.replace(anchor, gallery_poll + anchor, 1)
    write_if_changed(path, text, dry_run)


def patch_epd_spi(path: Path, dry_run: bool) -> None:
    text = path.read_text(encoding="utf-8")
    for pin in ("EPD_RESET", "EPD_CS"):
        enable = f"    gpio_set_output_en({pin}, 1);"
        high = f"    gpio_write({pin}, 1);"
        text = text.replace(enable + "\n" + high, high + "\n" + enable, 1)
        if high + "\n" + enable not in text:
            raise RuntimeError(f"epd_spi.c: unsupported {pin} output configuration")
    cmd = "void EPD_WriteCmd(unsigned char cmd)\n{\n"
    restore = "    if (!gpio_is_output_en(EPD_CS)) EPD_init();\n"
    if cmd + restore not in text:
        if cmd + "    gpio_write(EPD_CS, 0);" not in text:
            raise RuntimeError("epd_spi.c: missing command entry")
        text = text.replace(cmd, cmd + restore, 1)
    write_if_changed(path, text, dry_run)


def patch_app_config(path: Path, dry_run: bool) -> None:
    text = path.read_text(encoding="utf-8")
    if "#define BOWTZ_CONN_MIN" not in text:
        settings = ("#define ADVERTISING_INTERVAL 400\n#define BOWTZ_CONN_MIN 12u\n"
                    "#define BOWTZ_CONN_MAX 24u\n#define BOWTZ_CONN_TIMEOUT 400u\n")
        text, count = re.subn(r"(?m)^#define[ \t]+ADVERTISING_INTERVAL\b[^\n]*\n", settings, text, count=1)
        if not count:
            text = settings + text
    start = text.find("\tEPD_BLE_PS_H,")
    end_marker = "EPD_BLE_CMD_OUT_DESC_H,"
    if start < 0:
        # Already patched; verify that the complete handle sequence exists.
        needed = ("EPD_BLE_CMD_OUT_CCC_H", "EPD_BLE_VER_CD_H", "EPD_BLE_VER_DP_H", "WZBZ_CMD_CCC_H")
        if all(name in text for name in needed):
            write_if_changed(path, text, dry_run)
            return
        raise RuntimeError("app_config.h EPD_BLE handle block not found")
    end = text.find(end_marker, start)
    if end < 0:
        # The new sequence intentionally retains EPD_BLE_PS_H but removes
        # the old descriptor handle. Accept only the complete patched sequence.
        needed = ("EPD_BLE_CMD_OUT_CCC_H", "EPD_BLE_VER_CD_H", "EPD_BLE_VER_DP_H", "WZBZ_CMD_CCC_H")
        if all(text.find(name, start) >= 0 for name in needed):
            write_if_changed(path, text, dry_run)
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
        "\tEPD_BLE_VER_DP_H,\n"
        "\n#if BOWTZ_ENABLE_WZBZ_WEBUI\n\t//// WZBZ v1.1 WebUI compatibility ////\n"
        "\tWZBZ_PS_H,\n"
        "\tWZBZ_CMD_CD_H,\n"
        "\tWZBZ_CMD_DP_H,\n"
        "\tWZBZ_CMD_CCC_H,\n"
        "\tWZBZ_OTA_PS_H,\n"
        "\tWZBZ_OTA_CMD_CD_H,\n"
        "\tWZBZ_OTA_CMD_DP_H,\n"
        "\tWZBZ_OTA_CMD_CCC_H,\n#endif"
    )
    text = text[:start] + replacement + text[end:]
    if "#define WZBZ_CMD_OUT_DP_H" not in text:
        anchor = "}ATT_HANDLE;"
        if anchor not in text: raise RuntimeError("app_config.h ATT_HANDLE terminator not found")
        text = text.replace(anchor,anchor+"\n\n#define WZBZ_CMD_OUT_DP_H WZBZ_CMD_DP_H\n#define WZBZ_OTA_CMD_OUT_DP_H WZBZ_OTA_CMD_DP_H",1)
    write_if_changed(path, text, dry_run)


def patch_native_ota_att(text: str) -> str:
    if "static const u8 my_OtaServiceUUID[16]" not in text:
        legacy = re.search(r"static const\s+u16 my_OtaServiceUUID\b.*?// RxTx Char", text, re.S)
        if legacy:
            native = (
                "static const u8 my_OtaServiceUUID[16] = TELINK_OTA_UUID_SERVICE;\n"
                "static const u8 my_OtaUUID[16] = TELINK_SPP_DATA_OTA;\n"
                "static u8 my_OtaData[20] = {0};\n"
                "static u8 my_OtaCCC[2] = {0, 0};\n\n"
                "// RxTx Char"
            )
            text = text[:legacy.start()] + native + text[legacy.end():]

    if "my_OtaCharVal[19]" not in text:
        start = text.find("//// OTA attribute values")
        end = text.find("//// RxTx attribute values", start)
        if start >= 0 and end >= 0:
            native_value = (
                "//// OTA attribute values (Telink native legacy OTA protocol)\n"
                "static const u8 my_OtaCharVal[19] = {\n"
                "    CHAR_PROP_READ | CHAR_PROP_NOTIFY | CHAR_PROP_WRITE_WITHOUT_RSP,\n"
                "    U16_LO(OTA_CMD_OUT_DP_H), U16_HI(OTA_CMD_OUT_DP_H),\n"
                "    0x12,0x2B,0x0d,0x0c,0x0b,0x0a,0x09,0x08,\n"
                "    0x07,0x06,0x05,0x04,0x03,0x02,0x01,0x00\n"
                "};\n\n"
                "//// RxTx attribute values"
            )
            text = text[:start] + native_value + text[end + len("//// RxTx attribute values"): ]

    if "&inktag_ota_ui_write" not in text:
        table_start = text.find("static const attribute_t my_Attributes[]")
        if table_start < 0: table_start=text.find("static attribute_t my_Attributes[]")
        table_end = text.find("\n};", table_start)
        if table_start < 0 or table_end < 0:
            raise RuntimeError("app_att.c attribute table not found")
        table = text[table_start:table_end]
        marker = re.search(r"(?m)^[ \t]*/{30,}[^\n]*OTA[^\n]*$", table)
        if not marker:
            raise RuntimeError("app_att.c native OTA attribute block not found")
        start = table_start + marker.start()
        end = text.find("////////////////////////////////////// RxTx", start)
        if end < 0 or end > table_end:
            raise RuntimeError("app_att.c OTA attribute block terminator not found")
        native_rows = (
            "////////////////////////////////////// Telink native OTA //////////////////////////////////////////\n"
            "    {4,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID),(u8*)(my_OtaServiceUUID),0},\n"
            "    {0,ATT_PERMISSIONS_READ,2,sizeof(my_OtaCharVal),(u8*)(&my_characterUUID),(u8*)(my_OtaCharVal),0},\n"
            "    {0,ATT_PERMISSIONS_RDWR,16,sizeof(my_OtaData),(u8*)(my_OtaUUID),(u8*)(my_OtaData),&inktag_ota_ui_write,&otaRead},\n"
            "    {0,ATT_PERMISSIONS_RDWR,2,sizeof(my_OtaCCC),(u8*)(&clientCharacterCfgUUID),(u8*)(my_OtaCCC),0},\n"
        )
        text = text[:start] + native_rows + text[end:]
    text = re.sub(r"&(?:otaWrite|inktag_ota_ui_write)\s*,\s*&otaRead", "&inktag_ota_ui_write, &bowtz_ota_read", text)
    if "static int bowtz_ota_read(" not in text:
        anchor = "static u8 my_OtaData[20] = {0};"
        text = text.replace(anchor, anchor + "\n" + """static int bowtz_ota_read(void *packet)
{
    inktag_ota_ui_status(my_OtaData);
    return otaRead(packet);
}""", 1)
    if "uint8_t bowtz_ota_notify_status(" not in text:
        anchor = "static u8 my_OtaCCC[2] = {0, 0};"
        if anchor not in text:
            raise RuntimeError("app_att.c missing native OTA CCC")
        text = text.replace(anchor, anchor + "\n" + """uint8_t bowtz_ota_notify_status(uint8_t token)
{
    uint8_t status[20];
    if(!(my_OtaCCC[0]&1u)) return 0u;
    inktag_ota_ui_status(status);
    status[2]='N';status[3]=token;
    return (uint8_t)(bls_att_pushNotifyData(OTA_CMD_OUT_DP_H,status,sizeof(status))==BLE_SUCCESS);
}""", 1)
    return text


def patch_wzbz_att(text: str) -> str:
    decls = (
        "static const u8 my_WZBZ_ServiceUUID[16] = {0x38,0x9a,0x7d,0x21,0xd3,0x83,0x4e,0x04,0xba,0xa3,0xa9,0xeb,0x10,0x7b,0x18,0x13};\n"
        "static const u8 my_WZBZ_CharUUID[16] = {0xfe,0x82,0xea,0x56,0x53,0xe6,0x41,0x89,0xa7,0xf3,0x64,0x62,0x63,0x60,0x64,0x4b};\n"
        "static const u8 my_WZBZ_CharVal[19] = {CHAR_PROP_READ|CHAR_PROP_WRITE|CHAR_PROP_WRITE_WITHOUT_RSP|CHAR_PROP_NOTIFY,U16_LO(WZBZ_CMD_OUT_DP_H),U16_HI(WZBZ_CMD_OUT_DP_H),0xfe,0x82,0xea,0x56,0x53,0xe6,0x41,0x89,0xa7,0xf3,0x64,0x62,0x63,0x60,0x64,0x4b};\n"
        "static u8 my_WZBZ_Data[247];\n"
        "static const u16 my_WZBZ_OTA_ServiceUUID=0x221fu,my_WZBZ_OTA_CharUUID=0x331fu;\n"
        "static u8 my_WZBZ_OTA_Data[247];\n"
        "static const u8 my_WZBZ_OTA_CharVal[5]={CHAR_PROP_READ|CHAR_PROP_WRITE|CHAR_PROP_WRITE_WITHOUT_RSP|CHAR_PROP_NOTIFY,U16_LO(WZBZ_OTA_CMD_OUT_DP_H),U16_HI(WZBZ_OTA_CMD_OUT_DP_H),U16_LO(0x331fu),U16_HI(0x331fu)};\n"
        "static int wzbz_legacy_ota_att_write(void *packet){wzbz_legacy_ota_write(packet);return 0;}\n"
    )
    text = text.replace("static u8 my_WZBZ_OTA_Data[247],my_WZBZ_OTA_CCC[2]={0u,0u};", "static u8 my_WZBZ_OTA_Data[247];")
    text = text.replace("sizeof(my_WZBZ_OTA_CCC)", "sizeof(wzbz_legacy_ota_ccc)")
    text = text.replace("(u8*)(my_WZBZ_OTA_CCC)", "(u8*)(wzbz_legacy_ota_ccc)")
    text = text.replace("&inktag_telink_ble_write},", "&wzbz_inktag_att_write},")
    pattern = re.compile(r"(?ms)^static const u16 my_WZBZ_OTA_ServiceUUID.*?^}\\s*\\n")
    matches = list(pattern.finditer(text))
    for match in reversed(matches[1:]):
        text = text[:match.start()] + text[match.end():]
    if "static int wzbz_inktag_att_write(void *packet)" not in text:
        anchor = "static const u8 my_WZBZ_ServiceUUID[16]"
        if anchor not in text:
            anchor = "// Include attribute (Battery service)"
        wrapper = ("static int wzbz_inktag_att_write(void *packet)\n{\n"
                   "#if BOWTZ_ENABLE_WZBZ_WEBUI\n    wzbz_compat_deactivate();\n#endif\n"
                   "    return inktag_telink_ble_write(packet);\n}\n")
        if anchor not in text:
            raise RuntimeError("app_att.c WZBZ wrapper insertion anchor missing")
        text = text.replace(anchor, wrapper + anchor, 1)
    text = text.replace("&inktag_telink_ble_write},", "&wzbz_inktag_att_write},")
    if "static const u8 my_WZBZ_ServiceUUID[16]" not in text:
        anchor = "// Include attribute (Battery service)"
        if anchor not in text:
            raise RuntimeError("app_att.c battery include marker missing for WZBZ declarations")
        text = text.replace(anchor, decls + "\n" + anchor, 1)
    table_start = text.find("static const attribute_t my_Attributes[]")
    if table_start < 0: table_start=text.find("static attribute_t my_Attributes[]")
    table_end = text.find("\n};", table_start)
    if table_start < 0 or table_end < 0:
        raise RuntimeError("app_att.c ATT table unavailable for WZBZ services")
    table = text[table_start:table_end]
    additions = ""
    if "////////////////////////////////////// WZBZ WebUI" not in table:
        additions += (
            "\n    ////////////////////////////////////// WZBZ WebUI ////////////////////////////////////////////////\n"
            "    {4,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID),(u8*)(my_WZBZ_ServiceUUID),0},\n"
            "    {0,ATT_PERMISSIONS_READ,2,sizeof(my_WZBZ_CharVal),(u8*)(&my_characterUUID),(u8*)(my_WZBZ_CharVal),0},\n"
            "    {0,ATT_PERMISSIONS_WRITE,16,sizeof(my_WZBZ_Data),(u8*)(my_WZBZ_CharUUID),(u8*)(my_WZBZ_Data),(att_readwrite_callback_t)&wzbz_compat_write},\n"
            "    {0,ATT_PERMISSIONS_RDWR,2,sizeof(wzbz_compat_ccc),(u8*)(&clientCharacterCfgUUID),(u8*)(wzbz_compat_ccc),0},"
        )
    if "////////////////////////////////////// WZBZ legacy OTA" not in table:
        additions += (
            "\n    ////////////////////////////////////// WZBZ legacy OTA ///////////////////////////////////////////\n"
            "    {4,ATT_PERMISSIONS_READ,2,2,(u8*)(&my_primaryServiceUUID),(u8*)(&my_WZBZ_OTA_ServiceUUID),0},\n"
            "    {0,ATT_PERMISSIONS_READ,2,sizeof(my_WZBZ_OTA_CharVal),(u8*)(&my_characterUUID),(u8*)(my_WZBZ_OTA_CharVal),0},\n"
            "    {0,ATT_PERMISSIONS_WRITE,2,sizeof(my_WZBZ_OTA_Data),(u8*)(&my_WZBZ_OTA_CharUUID),(u8*)(my_WZBZ_OTA_Data),(att_readwrite_callback_t)&wzbz_legacy_ota_att_write},\n"
            "    {0,ATT_PERMISSIONS_RDWR,2,sizeof(wzbz_legacy_ota_ccc),(u8*)(&clientCharacterCfgUUID),(u8*)(wzbz_legacy_ota_ccc),0},"
        )
    if additions:
        text = text[:table_end] + additions + text[table_end:]
    return text


def guard_wzbz_att(text: str) -> str:
    gate = "#if BOWTZ_ENABLE_WZBZ_WEBUI\n"
    pairs = (("static const u8 my_WZBZ_ServiceUUID[16]", "// Include attribute (Battery service)"),
             ("    ////////////////////////////////////// WZBZ WebUI", "\n};"))
    for first, last in pairs:
        start = text.index(first)
        if text[:start].endswith(gate):
            continue
        end = text.index(last, start)
        text = text[:start] + gate + text[start:end].rstrip() + "\n#endif\n" + text[end:]
    return text


def patch_app_att(path: Path, dry_run: bool) -> None:
    text = path.read_text(encoding="utf-8")
    if '#include "inktag_telink_ble.h"' not in text:
        anchor = '#include "ble.h"'
        if anchor not in text:
            raise RuntimeError("app_att.c include anchor #include \"ble.h\" not found")
        text = text.replace(anchor, anchor + '\n#include "inktag_telink_ble.h"', 1)
    if '#include "inktag_ota_ui.h"' not in text:
        anchor = '#include "inktag_telink_ble.h"'
        if anchor not in text:
            raise RuntimeError("app_att.c InkTag adapter include not found")
        text = text.replace(anchor, anchor + '\n#include "inktag_ota_ui.h"', 1)

    text = patch_native_ota_att(text)
    text = text.replace("my_periConnParameters = {20, 40, 0, 1000};",
                        "my_periConnParameters = {BOWTZ_CONN_MIN, BOWTZ_CONN_MAX, 0, BOWTZ_CONN_TIMEOUT};")
    text = patch_wzbz_att(text)

    if '#include "battery.h"' not in text:
        text = text.replace('#include "ble.h"', '#include "ble.h"\n#include "battery.h"', 1)
    if '#include "wzbz_compat.h"' not in text:
        anchor = '#include "inktag_ota_ui.h"'
        if anchor not in text: raise RuntimeError("WZBZ include insertion anchor not found")
        text = text.replace(anchor,anchor+'\n#include "wzbz_compat.h"\n#include "wzbz_legacy_ota.h"',1)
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
        "extern u8 inktag_device_name_plain[INKTAG_DEVICE_NAME_MAX_BYTES];",
    )
    text=text.replace("extern u8 inktag_device_name_plain[INKTAG_DEVICE_NAME_MAX_BYTES];",
                      "extern u8 inktag_device_name_plain[INKTAG_DEVICE_NAME_MAX_BYTES];")
    text = text.replace(
        "sizeof(my_devName), (u8*)(&my_devNameUUID), (u8*)(my_devName)",
        "INKTAG_DEVICE_NAME_MAX_BYTES - 1u, (u8*)(&my_devNameUUID), (u8*)(inktag_device_name_plain)",
    )
    text=text.replace("sizeof(inktag_device_name_plain) - 1u, (u8*)(&my_devNameUUID)",
                      "INKTAG_DEVICE_NAME_MAX_BYTES - 1u, (u8*)(&my_devNameUUID)")
    text=text.replace("static const attribute_t my_Attributes[] =", "static attribute_t my_Attributes[] =")
    table_sig="my_Attributes[3].attrLen=inktag_device_name_length;"
    if table_sig not in text and "void my_att_init(void)" in text:
        text=text.replace("bls_att_setAttributeTable ((u8 *)my_Attributes);",
                          "my_Attributes[3].attrLen=inktag_device_name_length;\n\tbls_att_setAttributeTable ((u8 *)my_Attributes);",1)

    if "my_EPD_BLEVersionUUID" in text and "InkTag App V2" in text:
        # Repair an already-applied overlay too: previous builds used uuidLen=16
        # for the Primary Service attribute, but its type UUID (0x2800) is 2 bytes.
        old_service_row = "{6,ATT_PERMISSIONS_READ,16,16,(u8*)(&my_primaryServiceUUID),(u8*)(&my_EPD_BLE_ServiceUUID),0},"
        new_service_row = "{6,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID),(u8*)(&my_EPD_BLE_ServiceUUID),0},"
        if old_service_row in text:
            text = text.replace(old_service_row, new_service_row, 1)
        elif new_service_row not in text:
            raise RuntimeError("InkTag Primary Service ATT declaration not found or has unexpected shape")
        write_if_changed(path, guard_wzbz_att(text), dry_run)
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
    {0,ATT_PERMISSIONS_READ,16,sizeof(my_EPD_BLE_VersionValue),(u8*)(&my_EPD_BLEVersionUUID),(u8*)(my_EPD_BLE_VersionValue),0},
    ////////////////////////////////////// WZBZ WebUI ////////////////////////////////////////////////
    {4,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID),(u8*)(my_WZBZ_ServiceUUID),0},
    {0,ATT_PERMISSIONS_READ,2,sizeof(my_WZBZ_CharVal),(u8*)(&my_characterUUID),(u8*)(my_WZBZ_CharVal),0},
    {0,ATT_PERMISSIONS_WRITE,16,sizeof(my_WZBZ_Data),(u8*)(my_WZBZ_CharUUID),(u8*)(my_WZBZ_Data),(att_readwrite_callback_t)&wzbz_compat_write},
    {0,ATT_PERMISSIONS_RDWR,2,sizeof(wzbz_compat_ccc),(u8*)(&clientCharacterCfgUUID),(u8*)(wzbz_compat_ccc),0},'''
    text = text[:attr_start] + attrs + text[attr_end:]
    text = patch_wzbz_att(text)
    write_if_changed(path, guard_wzbz_att(text), dry_run)


def patch_ble(path: Path, dry_run: bool) -> None:
    text = path.read_text(encoding="utf-8")
    text = re.sub(r'(?m)^[ \t]*app_note_ble_(?:connected|disconnected)\(\);\n', '', text)
    if '#include "ota.h"' not in text:
        anchor = '#include "flash.h"'
        if anchor not in text:
            raise RuntimeError("ble.c flash.h include anchor not found")
        text = text.replace(anchor, anchor + '\n#include "ota.h"', 1)
    if '#include "inktag_telink_ble.h"' not in text:
        anchor = '#include "flash.h"'
        if anchor not in text:
            raise RuntimeError("ble.c include anchor #include \"flash.h\" not found")
        text = text.replace(anchor, anchor + '\n#include "inktag_telink_ble.h"', 1)

    text = re.sub(r"(?m)^const uint8_t bowtz_ble_name_suffix_marker.*\n", "", text)
    name_pattern = re.compile(r"(?m)^RAM uint8_t inktag_device_name_plain\[(?:14|INKTAG_DEVICE_NAME_MAX_BYTES)\][^\n]*$")
    name_match = name_pattern.search(text)
    array_start = name_match.start() if name_match else text.find("RAM uint8_t ble_name[] =")
    array_end_marker = "RAM uint8_t mac_public[6];"
    array_end = text.find(array_end_marker, array_start)
    if array_start < 0 or array_end < 0:
        raise RuntimeError("ble.c BLE advertising arrays not found")
    arrays = r'''const uint8_t bowtz_ble_name_suffix_marker[10] = "BNM2------";
RAM uint8_t inktag_device_name_plain[INKTAG_DEVICE_NAME_MAX_BYTES] = "IKT_TL_000000";
RAM uint8_t inktag_device_name_length=13u;
RAM uint8_t ble_name[20];
RAM uint8_t advertising_data[28];

uint8_t bowtz_ble_apply_suffix(const uint8_t suffix[6])
{
    uint8_t data[sizeof(advertising_data)];
    uint8_t length=(uint8_t)(11u+inktag_device_name_length);
    memcpy(data,advertising_data,length);
    memcpy(data+12u,suffix,6u);
    if(bls_ll_setAdvData(data,length)!=BLE_SUCCESS) return 0u;
    memcpy(advertising_data,data,length);
    memcpy(ble_name+9u,suffix,6u);
    memcpy(inktag_device_name_plain+7u,suffix,6u);
    return 1u;
}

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

    if "bowtz_ota_init();" not in text:
        ota_anchor = "blc_gap_peripheral_init();"
        if ota_anchor not in text:
            raise RuntimeError("ble.c blc_gap_peripheral_init() OTA initialization anchor not found")
        text = text.replace(ota_anchor, ota_anchor + "\n\t/* Register native Telink dual-bank OTA before publishing ATT services. */\n\tbowtz_ota_init();", 1)

    # Normalize the connection policy on clean and previously patched trees.
    state_anchor = "RAM uint8_t ota_started = 0;"
    if state_anchor not in text:
        raise RuntimeError("ble.c connection state anchor not found")
    state_lines = ("static RAM uint32_t ble_connection_started;\n"
                   "static RAM uint32_t ble_hello_queued_at;\n"
                   "static RAM uint8_t ble_connection_warming_up;\n"
                   "static RAM uint8_t ble_connection_params_pending;")
    for line in state_lines.splitlines():
        text = text.replace(line + "\n", "")
    text = text.replace(state_anchor, state_anchor + "\n" + state_lines, 1)

    for name, state in (
        ("connect", "\tble_connection_started = clock_time();\n"
                    "\tble_connection_warming_up = 1u;\n"
                    "\tble_connection_params_pending = 1u;\n"
                    "\tbls_pm_setSuspendMask(SUSPEND_DISABLE);"),
        ("disconnect", "\tble_connection_warming_up = 0;\n"
                       "\tble_connection_params_pending = 0u;"),
    ):
        cb = re.search(r"(\bvoid\s+ble_" + name + r"_callback\s*\([^)]*\)\s*\{)(.*?)(\n\})", text, re.S)
        body = re.sub(r"(?m)^[ \t]*(?:ble_connection_(?:started|warming_up|params_pending) = [^;]+;|"
                      r"ble_set_connection_speed\((?:200|12)\);|bls_pm_setSuspendMask\(SUSPEND_DISABLE\);)(?:\n|$)", "", cb[2])
        body = re.sub(r"(?m)^[ \t]*if \(bls_ll_getConnectionInterval\(\) > BOWTZ_CONN_MAX \|\| bls_ll_getConnectionLatency\(\)\)\s*\n(?=[ \t]*bls_l2cap_requestConnParamUpdate\(BOWTZ_CONN_MIN,)", "", body)
        body = re.sub(r"(?m)^[ \t]*bls_l2cap_requestConnParamUpdate\(BOWTZ_CONN_MIN, BOWTZ_CONN_MAX, 0, BOWTZ_CONN_TIMEOUT\);\n?", "", body)
        anchor = "inktag_telink_ble_" + name + "();"
        body = body.replace(anchor, anchor + "\n" + state, 1)
        text = text[:cb.start(2)] + body + text[cb.end(2):]

    pm = re.search(r"((?:_attribute_ram_code_\s+)?void\s+blt_pm_proc\s*\([^)]*\)\s*\{)(.*?)(\n\})", text, re.S)
    if not pm:
        raise RuntimeError("ble.c blt_pm_proc() anchor not found")
    pm_body = r'''
	if (ble_connection_warming_up) {
		if (!clock_time_exceed(ble_connection_started, 2000u*CLOCK_16M_SYS_TIMER_CLK_1MS)) {
			bls_pm_setSuspendMask(SUSPEND_DISABLE);
			return;
		}
		ble_connection_warming_up = 0u;
	}
	if (inktag_telink_hello_pending()) {
		bls_pm_setSuspendMask(SUSPEND_DISABLE);
		return;
	}
	if (ble_connection_params_pending == 2u &&
	    clock_time_exceed(ble_hello_queued_at, 1000u*CLOCK_16M_SYS_TIMER_CLK_1MS)) {
		ble_connection_params_pending = 0u;
		if (bls_ll_getConnectionInterval() > BOWTZ_CONN_MAX || bls_ll_getConnectionLatency())
			bls_l2cap_requestConnParamUpdate(BOWTZ_CONN_MIN, BOWTZ_CONN_MAX, 0, BOWTZ_CONN_TIMEOUT);
	}
	bls_pm_setSuspendMask(SUSPEND_ADV | DEEPSLEEP_RETENTION_ADV | SUSPEND_CONN | DEEPSLEEP_RETENTION_CONN);'''
    text = text[:pm.start(2)] + pm_body + text[pm.end(2):]
    hook = r'''_attribute_ram_code_ void ble_note_handshake_complete(void)
{
    if (ble_connected && ble_connection_params_pending == 1u) {
        /* This hook runs only after Telink queues the first HELLO reply. */
        ble_hello_queued_at = clock_time();
        ble_connection_params_pending = 2u;
    }
}'''
    old_hook = re.search(r"(?m)^(?:_attribute_ram_code_ )?void ble_note_handshake_complete\(void\)\n\{.*?\n\}", text, re.S)
    if old_hook:
        text = text[:old_hook.start()] + hook + text[old_hook.end():]
    else:
        anchor = re.search(r"(?m)^(?:_attribute_ram_code_ )?void blt_pm_proc\(", text)
        text = text[:anchor.start()] + hook + "\n\n" + text[anchor.start():]

    name_code = r'''// InkTag TLSR discovery name: IKT_TL_ plus the last three MAC bytes.
    const char *hex_ascii="0123456789ABCDEF";
    static const uint8_t manufacturer[]={5u,0xffu,0xf7u,0x04u,0x02u,0x03u};
    inktag_device_name_plain[7]=hex_ascii[mac_public[2]>>4];
    inktag_device_name_plain[8]=hex_ascii[mac_public[2]&0x0fu];
    inktag_device_name_plain[9]=hex_ascii[mac_public[1]>>4];
    inktag_device_name_plain[10]=hex_ascii[mac_public[1]&0x0fu];
    inktag_device_name_plain[11]=hex_ascii[mac_public[0]>>4];
    inktag_device_name_plain[12]=hex_ascii[mac_public[0]&0x0fu];
    bowtz_ble_resolve_suffix(inktag_device_name_plain+7u,bowtz_ble_name_suffix_marker);
    inktag_device_name_length=13u;
    memset(inktag_device_name_plain+13u,0,INKTAG_DEVICE_NAME_MAX_BYTES-13u);
    if (bowtz_ota_recovery_active()) {
        memcpy(inktag_device_name_plain+13u,"_OTA",4u);
        inktag_device_name_length=17u;
    }
    memset(ble_name,0,sizeof(ble_name));
    ble_name[0]=(uint8_t)(inktag_device_name_length+1u);ble_name[1]=0x09u;
    memcpy(ble_name+2u,inktag_device_name_plain,inktag_device_name_length);
    memset(advertising_data,0,sizeof(advertising_data));
    advertising_data[0]=2u;advertising_data[1]=0x01u;advertising_data[2]=0x06u;
    advertising_data[3]=(uint8_t)(inktag_device_name_length+1u);advertising_data[4]=0x09u;
    memcpy(advertising_data+5u,inktag_device_name_plain,inktag_device_name_length);
    memcpy(advertising_data+5u+inktag_device_name_length,manufacturer,sizeof(manufacturer));

    '''
    if ("InkTag TLSR discovery name:" in text):
        name_start=text.index("// InkTag TLSR discovery name:")
        name_end=text.index("////// Controller Initialization",name_start)
        text=text[:name_start]+name_code+text[name_end:]
    else:
        name_start=text.find("// Set the BLE Name to the last three MACs")
        name_end=text.find("////// Controller Initialization",name_start)
        if name_start<0 or name_end<0:
            raise RuntimeError("ble.c BLE name initialization block not found")
        text=text[:name_start]+name_code+text[name_end:]

    adv_pattern=re.compile(r"bls_ll_setAdvData\(\(uint8_t \*\)advertising_data,\s*sizeof\(advertising_data\)\);",re.S)
    new_adv="bls_ll_setAdvData((uint8_t *)advertising_data,\n                      (uint8_t)(11u+inktag_device_name_length));"
    old_scan="bls_ll_setScanRspData((uint8_t *)ble_name, sizeof(ble_name));"
    scan_rsp="bls_ll_setScanRspData((uint8_t *)inktag_scan_rsp, sizeof(inktag_scan_rsp));"
    if adv_pattern.search(text):
        text=adv_pattern.sub(new_adv,text,count=1)
    elif "bls_ll_setAdvData((uint8_t *)advertising_data," not in text:
        if old_scan not in text:
            raise RuntimeError("ble.c advertising/scan-response setup anchor not found")
        text=text.replace(old_scan,new_adv+"\n\t"+scan_rsp,1)
    if scan_rsp not in text:
        if old_scan not in text: raise RuntimeError("ble.c scan-response setup anchor not found")
        text=text.replace(old_scan,scan_rsp,1)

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



def patch_main(path: Path, dry_run: bool) -> None:
    text = path.read_text(encoding="utf-8")
    if '#include "ota.h"' not in text:
        anchor = '#include "app.h"'
        if anchor not in text:
            raise RuntimeError("main.c app.h include anchor not found")
        text = text.replace(anchor, anchor + '\n#include "ota.h"', 1)
    if "bowtz_ota_configure_early();" not in text:
        anchor = "cpu_wakeup_init();"
        if anchor not in text:
            raise RuntimeError("main.c cpu_wakeup_init() anchor not found")
        text = text.replace(anchor, "/* Configure the Telink dual-bank map before the BLE/system stack starts. */\n    bowtz_ota_configure_early();\n    " + anchor, 1)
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
    "epd.c",
    "flash.c",
    "flash.h",
    "app.c",
    "main.c",
    "time.c",
    "app_config.h",
    "app_att.c",
    "ble.c",
    "epd.h",
    "epd_uc8176.c",
    "epd_spi.c",
)
PORT_OBJECT_BASENAMES = {Path(obj).name for obj in OBJECTS}
OVERLAY_SIGNATURES = {
    "app.c": ("inktag_telink_ble_process", "inktag_telink_ble.h", "bowtz_rgb_led_init"),
    "main.c": ("bowtz_ota_configure_early", "ota.h"),
    "app_config.h": ("EPD_BLE_CMD_OUT_CCC_H", "EPD_BLE_VER_DP_H"),
    "app_att.c": ("my_EPD_BLEVersionUUID", "InkTag App V2", "inktag_telink_ble_write", "inktag_ota_ui_write", "my_WZBZ_ServiceUUID", "wzbz_compat_write"),
    "ble.c": ("inktag_device_name_plain", "inktag_scan_rsp"),
    "epd.c": ("m_frame_valid", "epd_ota_display"),
    "epd.h": ("EPD_420_refresh_start",),
    "epd_uc8176.c": ("EPD_420_refresh_start",),
    "epd_spi.c": ("if (!gpio_is_output_en(EPD_CS)) EPD_init();",),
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
    patch_main(src / "main.c", args.dry_run)
    patch_epd_driver(src / "epd.h", src / "epd_uc8176.c", args.dry_run)
    patch_epd_spi(src / "epd_spi.c", args.dry_run)
    patch_app(src / "app.c", args.dry_run)

    print(("Dry-run validation" if args.dry_run else "InkTag App V2 BOWTZ overlay applied") +
          ". InkTag V2, WZBZ WebUI GATT, WZBZ image/table/settings paths, and both OTA services are integrated; "
          "gallery/slideshow require a qualified Flash partition; signed InkTag Recovery is not implemented.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
