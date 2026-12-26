import importlib.util
import tempfile
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "apply_overlay.py"
spec = importlib.util.spec_from_file_location("apply_overlay", SCRIPT)
module = importlib.util.module_from_spec(spec)
assert spec and spec.loader
spec.loader.exec_module(module)
assert module.COPY_MAP["flash.c"] == "flash.c"
assert module.COPY_MAP["flash.h"] == "flash.h"
assert module.COPY_MAP["time.c"] == "time.c"
assert module.COPY_MAP["inktag_ota_progress.c"] == "inktag_ota_progress.c"
assert module.COPY_MAP["inktag_ota_ui.c"] == "inktag_ota_ui.c"
assert module.COPY_MAP["ota_ui_font.h"] == "ota_ui_font.h"
for wzbz_source in ("wzbz_compat.c", "wzbz_legacy_ota.c", "wzbz_storage.c", "wzbz_scene_ui.c"):
    assert module.COPY_MAP[wzbz_source] == wzbz_source


def write(path: Path, value: str) -> None:
    path.write_text(value, encoding="utf-8")


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp) / "BOWTZ"
    src = root / "tlsr8359" / "firmware" / "src"
    src.mkdir(parents=True)
    slash = chr(92)
    nl = chr(10)

    project = src / "project.mk"
    write(project,
          "OBJS +=" + nl +
          "$(OUT_PATH)/app.o " + slash + nl +
          "$(OUT_PATH)/ota.o " + slash + nl +
          "$(OUT_PATH)/main.o" + nl)
    module.patch_project_mk(project, dry_run=False)
    mk_first = project.read_text(encoding="utf-8")
    for obj in module.OBJECTS:
        assert obj in mk_first
    assert "$(OUT_PATH)/epd_calendar.o" in mk_first
    assert "$(OUT_PATH)/inktag_ota_progress.o" in mk_first
    assert "$(OUT_PATH)/inktag_ota_ui.o" in mk_first
    assert "$(OUT_PATH)/inktag_ota_progress.o" in mk_first
    assert "$(OUT_PATH)/inktag_ota_ui.o" in mk_first
    assert "inktag_v2_codec.o" not in mk_first
    assert (src / "project.mk.inktag-backup").exists()
    object_lines = [line for line in mk_first.splitlines()
                    if "$(OUT_PATH)/" in line]
    assert object_lines[-1] == "$(OUT_PATH)/main.o"
    assert all(line.rstrip().endswith(slash) for line in object_lines[:-1])
    module.patch_project_mk(project, dry_run=False)
    assert project.read_text(encoding="utf-8") == mk_first

    app = src / "app.c"
    write(app,
          '#include "time.h"' + nl +
          "void user_init_normal(void) {" + nl +
          "    init_flash();" + nl +
          "    init_ble();" + nl + "}" + nl +
          "void user_init_deepRetn(void) {" + nl +
          "    blc_ll_recoverDeepRetention();" + nl + "}" + nl +
          "void main_loop(void) {" + nl +
          "    blt_sdk_main_loop();" + nl +
          "    if (first_draw_pending || force_refresh_flag ||" + nl +
          "        ((now - last_draw_unix) >= interval_sec)) {" + nl +
          "        last_draw_unix = now;" + nl +
          "        epd_display(now, ble_get_connected(), 0, 0);" + nl +
          "    }" + nl +
          "    blt_pm_proc();" + nl + "}" + nl)
    module.patch_app(app, dry_run=False)
    app_first = app.read_text(encoding="utf-8")
    assert '#include "bowtz_rgb_led.h"' in app_first
    assert '#include "inktag_telink_ble.h"' in app_first
    assert "bowtz_rgb_led_init();" in app_first
    assert app_first.count("bowtz_rgb_led_init();") == 1
    assert "inktag_telink_led_output_active()" in app_first
    assert "bls_pm_setSuspendMask(SUSPEND_DISABLE);" in app_first
    assert "inktag_telink_ble_process();" in app_first
    assert "inktag_ota_ui_process(1u)" in app_first
    assert "inktag_ota_ui_process(0u)" in app_first
    assert "bls_pm_setAppWakeupLowPower" not in app_first
    assert "last_draw_unix = now;\n        bls_pm_setSuspendMask(SUSPEND_DISABLE);" in app_first
    assert "inktag_ota_ui_process(1u)" in app_first
    assert "inktag_ota_ui_process(0u)" in app_first
    assert '#include "inktag_diag_config.h"' in app_first
    assert "#if !INKTAG_DIAG_DISABLE_BLE_RUNTIME" in app_first
    assert "blt_sdk_main_loop();" in app_first
    assert "#else" in app_first and "#endif" in app_first
    assert "inktag_telink_static_display_active()" in app_first
    assert "wzbz_compat_init();" in app_first
    assert app_first.index("init_ble();") < app_first.index("wzbz_compat_init();")
    assert "wzbz_compat_process(now,ble_get_connected());" in app_first
    assert "!wzbz_compat_active()" in app_first
    assert "!inktag_telink_auto_refresh_held()" in app_first
    assert "inktag_telink_calendar_active()" in app_first
    assert "epd_display_voltage_due(now)" in app_first
    assert "inktag_telink_device_info_active()" in app_first
    assert "epd_display_device_info(now);" in app_first
    assert "bowtz_ota_recovery_init();" in app_first
    assert "bowtz_ota_recovery_transfer_started();" in app_first
    assert "bowtz_ota_recovery_process();" in app_first
    assert "epd_calendar_display(now, ble_get_connected(), inktag_telink_week_start())" in app_first
    assert "now / 86400u != last_draw_unix / 86400u" in app_first
    assert '#include "epd_calendar.h"' in app_first
    assert (src / "app.c.inktag-backup").exists()
    module.patch_app(app, dry_run=False)
    assert app.read_text(encoding="utf-8") == app_first

    app_config = src / "app_config.h"
    write(app_config,
          "\tEPD_BLE_PS_H," + nl +
          "\tEPD_BLE_CMD_OUT_CD_H," + nl +
          "\tEPD_BLE_CMD_OUT_DP_H," + nl +
          "\tEPD_BLE_CMD_OUT_DESC_H," + nl +
          "\tATT_END_H," + nl + "}ATT_HANDLE;" + nl)
    module.patch_app_config(app_config, dry_run=False)
    config_first = app_config.read_text(encoding="utf-8")
    assert "EPD_BLE_CMD_OUT_CCC_H" in config_first
    assert "EPD_BLE_VER_CD_H" in config_first
    assert "EPD_BLE_VER_DP_H" in config_first
    assert "WZBZ_CMD_CCC_H" in config_first
    assert "WZBZ_OTA_CMD_CCC_H" in config_first
    assert "#define ADVERTISING_INTERVAL 400" in config_first
    assert "#define BOWTZ_CONN_MAX 24u" in config_first
    module.patch_app_config(app_config, dry_run=False)
    assert app_config.read_text(encoding="utf-8") == config_first

    main = src / "main.c"
    write(main, '#include "app.h"' + nl +
          "int main(void) {" + nl +
          "    cpu_wakeup_init();" + nl +
          "    return 0;" + nl + "}" + nl)
    module.patch_main(main, dry_run=False)
    main_first = main.read_text(encoding="utf-8")
    assert '#include "ota.h"' in main_first
    assert main_first.index("bowtz_ota_configure_early();") < main_first.index("cpu_wakeup_init();")
    module.patch_main(main, dry_run=False)
    assert main.read_text(encoding="utf-8") == main_first
    assert (src / "main.c.inktag-backup").exists()

    spi = src / "epd_spi.c"
    write(spi, nl.join([
        "    gpio_set_output_en(EPD_RESET, 1);", "    gpio_write(EPD_RESET, 1);",
        "    gpio_set_output_en(EPD_CS, 1);", "    gpio_write(EPD_CS, 1);",
        "void EPD_WriteCmd(unsigned char cmd)", "{", "    gpio_write(EPD_CS, 0);", "}", ""]))
    module.patch_epd_spi(spi, dry_run=False)
    spi_first = spi.read_text(encoding="utf-8")
    assert spi_first.index("gpio_write(EPD_RESET, 1)") < spi_first.index("gpio_set_output_en(EPD_RESET, 1)")
    assert spi_first.index("if (!gpio_is_output_en(EPD_CS)) EPD_init();") < spi_first.index("gpio_write(EPD_CS, 0);")
    module.patch_epd_spi(spi, dry_run=False)
    assert spi.read_text(encoding="utf-8") == spi_first

    epd_h = src / "epd.h"
    epd_c = src / "epd_uc8176.c"
    write(epd_h, "void EPD_420_refresh(void);" + nl)
    write(epd_c,
          "void EPD_420_refresh(void)" + nl +
          "{" + nl +
          "    EPD_WriteCmd(0x22);" + nl +
          "    EPD_WriteData(0xF7);" + nl +
          "    EPD_WriteCmd(0x20);" + nl +
          "    epd_wait_idle(30000);" + nl + "}" + nl)
    module.patch_epd_driver(epd_h, epd_c, dry_run=False)
    epd_h_first = epd_h.read_text(encoding="utf-8")
    epd_c_first = epd_c.read_text(encoding="utf-8")
    assert "EPD_420_refresh_start" in epd_h_first
    assert "void EPD_420_refresh_start(void)" in epd_c_first
    assert "EPD_420_refresh_start();" in epd_c_first
    module.patch_epd_driver(epd_h, epd_c, dry_run=False)
    assert epd_h.read_text(encoding="utf-8") == epd_h_first
    assert epd_c.read_text(encoding="utf-8") == epd_c_first

    app_att = src / "app_att.c"
    write(app_att,
          '#include "ble.h"' + nl +
          "static const u8 my_devName[] = {'B','O','W','T','Z'};" + nl +
          "static const u16 my_OtaServiceUUID = 0x221f;" + nl +
          "static const u16 my_OtaUUID = 0x331f;" + nl +
          "static u8 my_OtaData; static u8 my_OtaCCC[2];" + nl +
          "// RxTx Char" + nl +
          "//// OTA attribute values" + nl +
          "static const u8 my_OtaCharVal[5] = {0};" + nl +
          "//// RxTx attribute values" + nl +
          "(void)sizeof(my_devName), (u8*)(&my_devNameUUID), (u8*)(my_devName)" + nl +
          "// EPD_BLE Char." + nl +
          "#define EPD_BLE_CHAR_UUID 0xfe, 0x82, 0xea, 0x56, 0x53, 0xe6, 0x41, 0x89, 0xa7, 0xf3, 0x64, 0x62, 0x63, 0x60, 0x64, 0x4b" + nl +
          "static u8 my_EPD_BLE_Data;" + nl +
          "// Include attribute (Battery service)" + nl +
          "static const attribute_t my_Attributes[] = {" + nl +
          "    ////////////////////////////////////// OTA" + nl +
          "    {4,ATT_PERMISSIONS_READ,2,2,0,0,0}," + nl +
          "    {0,ATT_PERMISSIONS_READ,2,5,0,0,0}," + nl +
          "    {0,ATT_PERMISSIONS_WRITE,2,20,0,0,&otaWrite,&otaRead}," + nl +
          "    {0,ATT_PERMISSIONS_RDWR,2,2,0,0,0}," + nl +
          "    ////////////////////////////////////// RxTx" + nl +
          "    ////////////////////////////////////// EPD_BLE" + nl +
          "    {3,0,2,16,0,0,0,0}," + nl + "};" + nl +
          "void my_att_init(void) {" + nl +
          "    bls_att_setAttributeTable ((u8 *)my_Attributes);" + nl + "}" + nl)
    module.patch_app_att(app_att, dry_run=False)
    att_first = app_att.read_text(encoding="utf-8")
    assert "my_EPD_BLEVersionUUID" in att_first
    assert "#define EPD_BLE_CHAR_UUID 0xfe, 0x82, 0xea, 0x56" in att_first
    # The legacy UUID used to sit inside the block replaced by the overlay.
    # It must be moved before that block and retained exactly once.
    assert att_first.count("#define EPD_BLE_CHAR_UUID") == 1
    assert att_first.index("#define EPD_BLE_CHAR_UUID") < att_first.index("// InkTag App V2")
    assert "my_EPD_BLE_CMD" not in att_first
    assert "inktag_telink_ble_write" in att_first
    assert "inktag_device_name_plain" in att_first
    assert "extern u8 inktag_device_name_plain[INKTAG_DEVICE_NAME_MAX_BYTES];" in att_first
    assert "my_Attributes[3].attrLen=inktag_device_name_length;" in att_first
    assert "static attribute_t my_Attributes[]" in att_first
    assert "my_Attributes[3].attrLen=inktag_device_name_length;" in att_first
    assert "INKTAG_DEVICE_NAME_MAX_BYTES - 1u" in att_first
    assert "inktag_ota_ui_write" in att_first
    assert "&inktag_ota_ui_write" in att_first and "&bowtz_ota_read" in att_first and "inktag_ota_ui_status(my_OtaData)" in att_first
    assert "TELINK_OTA_UUID_SERVICE" in att_first
    assert att_first.count("uint8_t bowtz_ota_notify_status(")==1
    assert "CHAR_PROP_WRITE_WITHOUT_RSP" in att_first
    # Primary Service attribute type is the 16-bit 0x2800 UUID, while its value is 128-bit.
    assert "{6,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID)" in att_first
    assert "{6,ATT_PERMISSIONS_READ,16,16,(u8*)(&my_primaryServiceUUID)" not in att_first
    # Telink attribute_t has seven fields; the overlay must not emit an
    # accidental eighth initializer (which fails the TC32 C build).
    att_rows = [line.strip() for line in att_first.splitlines()
                if line.strip().startswith("{") and "ATT_PERMISSIONS_" in line]
    assert len(att_rows) == 18
    callbacks = ("inktag_ota_ui_write", "wzbz_inktag_att_write", "wzbz_compat_write", "wzbz_legacy_ota_att_write")
    bad_att_rows = [(row, row.rstrip(",").count(",")) for row in att_rows
                    if not any(callback in row for callback in callbacks) and row.rstrip(",").count(",") != 6]
    assert not bad_att_rows, f"Non-OTA ATT rows must have seven fields: {bad_att_rows}"
    callback_rows = [row for row in att_rows if any(callback in row for callback in callbacks)]
    assert len(callback_rows) == 4
    assert all(row.rstrip(",").count(",") == (7 if "inktag_ota_ui_write" in row else 6) for row in callback_rows)
    assert "my_WZBZ_ServiceUUID" in att_first and "my_WZBZ_OTA_ServiceUUID" in att_first
    # Simulate a source tree carrying the previously applied, incorrect row.
    correct_service_row = "{6,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID),(u8*)(&my_EPD_BLE_ServiceUUID),0},"
    legacy_bad_service_row = "{6,ATT_PERMISSIONS_READ,16,16,(u8*)(&my_primaryServiceUUID),(u8*)(&my_EPD_BLE_ServiceUUID),0},"
    app_att.write_text(att_first.replace(correct_service_row, legacy_bad_service_row, 1), encoding="utf-8")
    module.patch_app_att(app_att, dry_run=False)
    att_first = app_att.read_text(encoding="utf-8")
    assert correct_service_row in att_first
    assert legacy_bad_service_row not in att_first
    module.patch_app_att(app_att, dry_run=False)
    assert app_att.read_text(encoding="utf-8") == att_first
    # The idempotent path must still persist the restored legacy UUID define.
    assert "#define EPD_BLE_CHAR_UUID 0xfe, 0x82, 0xea, 0x56" in att_first

    ble = src / "ble.c"
    write(ble,
          '#include "flash.h"' + nl +
          "RAM uint8_t ble_connected = 0;" + nl +
          "RAM uint8_t ota_started = 0;" + nl +
          "RAM uint8_t ble_name[] = {11,0x09,'B','O','W','T'};" + nl +
          "RAM uint8_t advertising_data[] = {1,2,3};" + nl +
          "RAM uint8_t mac_public[6];" + nl +
          "void ble_disconnect_callback(void) {" + nl +
          "\tble_connected = 0;" + nl +
          "\tota_started = 0;" + nl + "}" + nl +
          "void ble_connect_callback(void) {" + nl +
          "\tble_set_connection_speed(200);" + nl + "}" + nl +
          "void blt_pm_proc(void) {" + nl + "}" + nl +
          "// Set the BLE Name to the last three MACs" + nl +
          '    const char *hex_ascii = "0123456789ABCDEF";' + nl +
          "    ble_name[6] = hex_ascii[0];" + nl +
          "////// Controller Initialization  //" + nl +
          "void init_ble(void) {" + nl +
          "    uint8_t mac_random_static[6];" + nl +
          "    blc_initMacAddress(CFG_ADR_MAC, mac_public, mac_random_static);" + nl +
          "    blc_gap_peripheral_init();" + nl +
          "    extern void my_att_init();" + nl +
          "    my_att_init();" + nl +
          "    bls_ll_setScanRspData((uint8_t *)ble_name, sizeof(ble_name));" + nl +
          "}" + nl +
          "_attribute_ram_code_ void set_adv_data(int16_t temp, uint8_t battery_level, uint16_t battery_mv) {" + nl +
          "    advertising_data[0] = 1;" + nl + "}" + nl +
          "_attribute_ram_code_ void ble_send_temp(int16_t temp) {" + nl +
          "}" + nl)
    module.patch_ble(ble, dry_run=False)
    ble_first = ble.read_text(encoding="utf-8")
    assert "inktag_telink_ble.h" in ble_first
    assert "IKT_TL_000000" in ble_first
    assert "manufacturer[]={5u,0xffu,0xf7u,0x04u,0x02u,0x03u}" in ble_first
    assert "inktag_scan_rsp" in ble_first
    assert "bls_ll_setAdvData((uint8_t *)advertising_data," in ble_first
    assert "bowtz_ble_identity_load(mac_public)" in ble_first
    assert "bowtz_ble_identity_store(mac_public)" in ble_first
    assert "blc_initMacAddress(CFG_ADR_MAC" not in ble_first
    assert "mac_public[2]>>4" in ble_first
    assert ble_first.count('BNM2------')==1
    assert 'bowtz_ble_resolve_suffix(inktag_device_name_plain+7u,bowtz_ble_name_suffix_marker);' in ble_first
    assert 'bowtz_ble_apply_suffix(' in ble_first
    assert "memcpy(advertising_data+5u,inktag_device_name_plain,inktag_device_name_length);" in ble_first
    assert 'memcpy(inktag_device_name_plain+13u,"_OTA",4u);' in ble_first
    assert "bls_ll_setAdvData((uint8_t *)advertising_data," in ble_first
    assert 'memcpy(inktag_device_name_plain+13u,"_OTA",4u);' in ble_first
    assert "bls_ll_setAdvData((uint8_t *)advertising_data" in ble_first
    assert "inktag_telink_ble_disconnect();" in ble_first
    assert "inktag_telink_ble_connect();" in ble_first
    assert "bowtz_ota_init();" in ble_first
    assert "bowtz_ota_recovery_active()" in ble_first
    assert "INKTAG_DEVICE_NAME_MAX_BYTES" in ble_first
    assert ble_first.index("blc_gap_peripheral_init();") < ble_first.index("bowtz_ota_init();") < ble_first.index("my_att_init();")
    assert ble_first.count("ble_note_handshake_complete(void)") == 1
    assert "ble_connection_params_pending == 2u" in ble_first
    assert "clock_time_exceed(ble_hello_queued_at," in ble_first
    assert "inktag_telink_hello_pending()" in ble_first
    assert ble_first.count("ble_connection_params_pending = 1u;") == 1
    assert ble_first.count("ble_connection_params_pending = 0u;") == 2
    assert "bls_l2cap_requestConnParamUpdate(BOWTZ_CONN_MIN, BOWTZ_CONN_MAX, 0, BOWTZ_CONN_TIMEOUT);" in ble_first
    assert "ble_set_connection_speed(200);" not in ble_first
    assert '#include "ota.h"' in ble_first
    assert "bowtz_ota_init();" in ble_first
    module.patch_ble(ble, dry_run=False)
    ble_second = ble.read_text(encoding="utf-8")
    if ble_second != ble_first:
        import difflib
        diff = "\\n".join(difflib.unified_diff(ble_first.splitlines(), ble_second.splitlines(), fromfile="first", tofile="second", lineterm=""))
        raise AssertionError("patch_ble is not idempotent:\\n" + diff)
    assert ble_second.count('#include "inktag_telink_ble.h"') == 1
    assert ble_second.count("inktag_telink_ble_connect();") == 1
    assert ble_second.count("InkTag TLSR discovery name:") == 1

print("BOWTZ BLE/GATT overlay patcher tests: PASS")
