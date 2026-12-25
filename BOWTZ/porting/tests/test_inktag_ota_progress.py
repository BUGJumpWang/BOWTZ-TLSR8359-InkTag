from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OTA = (ROOT / "inktag_ota_ui.c").read_text(encoding="utf-8")
APP_ATT = (ROOT.parent / "tlsr8359/firmware/src/app_att.c").read_text(encoding="utf-8")
APP = (ROOT.parent / "tlsr8359/firmware/src/app.c").read_text(encoding="utf-8")

assert "otaWrite(packet)" in OTA
assert "inktag_ota_ui_process" in OTA
assert "inktag_ota_ui_process" in OTA
assert "inktag_ota_progress_accept" in OTA
assert "payload_length!=INKTAG_OTA_ATT_DATA_BYTES" in OTA
assert "bowtz_ota_staged_verify_begin(m_progress.total_bytes)" in OTA
assert "bowtz_ota_staged_verify_step" in OTA
assert "payload+2u,16u" in OTA
assert "OTA Complete. Resetting." in OTA
assert "&inktag_ota_ui_write" in APP_ATT
assert "inktag_ota_ui_process" in APP
assert "epd_ota_display" in OTA
assert "ota_program_offset" not in APP
print("InkTag OTA UI wiring: native Telink writer retained, tracked payload reaches display: PASS")
