#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
UPSTREAM="$ROOT/upstream/ink-tag-nrf52811/firmware/common"
OUT_CODEC="/tmp/inktag_v2_codec_test"
OUT_LED="/tmp/bowtz_rgb_led_test"
OUT_PROTOCOL="/tmp/inktag_protocol_core_test"
OUT_DISPLAY="/tmp/inktag_display_completion_test"
OUT_OTA_PROGRESS="/tmp/inktag_ota_progress_test"
OUT_OTA_UI="/tmp/inktag_ota_ui_test"
OUT_OTA_RECOVERY="/tmp/bowtz_ota_recovery_test"
OUT_WZBZ_OTA="/tmp/wzbz_legacy_ota_test"
OUT_WZBZ_STORAGE="/tmp/wzbz_storage_test"
OUT_WZBZ_SCENE="/tmp/wzbz_scene_ui_test"
OUT_WZBZ_COMPAT="/tmp/wzbz_compat_test"
OUT_TIMEKEEPER="/tmp/bowtz_timekeeper_test"
OUT_CALENDAR="/tmp/bowtz_calendar_test"

python3 -m py_compile "$ROOT/apply_overlay.py"
python3 "$ROOT/tests/test_apply_overlay.py"
python3 "$ROOT/tests/test_restore_baseline.py"
python3 "$ROOT/tests/test_tc32_string_compat.py"
python3 "$ROOT/tests/test_tc32_default_types_repair.py"
python3 "$ROOT/tests/check_target_sources_host_syntax.py"
python3 "$ROOT/tests/test_telink_stack_frame.py"
python3 "$ROOT/tests/test_wzbz_integration.py"
python3 "$ROOT/tests/test_ble_display_hold.py"
python3 "$ROOT/tests/test_offline_clock.py"
python3 "$ROOT/tests/test_timekeeping.py"
python3 "$ROOT/tests/test_inktag_indicator_clear_protocol.py"
python3 "$ROOT/../tools/test_ota_contract.py"
python3 "$ROOT/../tools/test_telink_ota_bin.py"
if command -v node >/dev/null; then
  node --test "$ROOT/../ota_uploader/protocol.test.mjs" "$ROOT/../ota_uploader/app.test.mjs"
  python3 "$ROOT/tests/test_native_ota_flow.py"
fi
python3 "$ROOT/tests/run_reference_ui_tests.py"
python3 "$ROOT/tests/test_reference_glyph_fit.py"
python3 "$ROOT/tests/test_inktag_ota_progress.py"
python3 "$ROOT/tests/test_ota_recovery.py"
python3 "$ROOT/tests/run_telemetry_tests.py"
python3 "$ROOT/tests/run_ble_identity_tests.py"
python3 "$ROOT/tests/test_bowtz_board.py"
python3 "$ROOT/tests/test_bowtz_gallery_store.py"
python3 "$ROOT/tests/test_inktag_gallery.py"

cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  "$ROOT/tests/test_bowtz_plane_polarity.c" \
  -o /tmp/bowtz_plane_polarity_test
/tmp/bowtz_plane_polarity_test

cc -std=c11 -O2 -Wall -Wextra -Werror \
  -I "$UPSTREAM/epd" -I "$UPSTREAM/protocol" \
  "$UPSTREAM/protocol/inktag_protocol_core.c" \
  "$UPSTREAM/protocol/inktag_packbits.c" \
  "$ROOT/tests/test_inktag_protocol_core.c" \
  -o "$OUT_PROTOCOL"
"$OUT_PROTOCOL"

cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  -I "$ROOT" "$ROOT/inktag_v2_codec.c" \
  "$ROOT/tests/test_inktag_v2_codec.c" -o "$OUT_CODEC"
"$OUT_CODEC"

cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic -DBOWTZ_BOARD_RUNTIME_LED_PINS=0 \
  -I "$ROOT/tests/stubs" -I "$ROOT" \
  "$ROOT/bowtz_rgb_led.c" "$ROOT/tests/test_bowtz_rgb_led.c" \
  -o "$OUT_LED"
"$OUT_LED"


cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  -I "$ROOT" "$ROOT/inktag_display_completion.c" \
  "$ROOT/tests/test_inktag_display_completion.c" -o "$OUT_DISPLAY"
"$OUT_DISPLAY"

cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  -I "$ROOT/tests/stubs" -I "$ROOT" \
  "$ROOT/epd_calendar.c" "$ROOT/tests/test_epd_calendar.c" \
  -o "$OUT_CALENDAR"
"$OUT_CALENDAR"

cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  -I "$ROOT" "$ROOT/inktag_ota_progress.c" \
  "$ROOT/tests/test_inktag_ota_progress.c" -o "$OUT_OTA_PROGRESS"
"$OUT_OTA_PROGRESS"

cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  -I "$ROOT/tests/ota_stubs" -I "$ROOT" \
  "$ROOT/inktag_ota_progress.c" "$ROOT/inktag_ota_ui.c" \
  "$ROOT/tests/test_inktag_ota_ui.c" -o "$OUT_OTA_UI"
"$OUT_OTA_UI"

cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  -I "$ROOT/tests/time_stubs" -I "$ROOT" \
  "$ROOT/time.c" "$ROOT/tests/test_timekeeping.c" -o "$OUT_TIMEKEEPER"
"$OUT_TIMEKEEPER"

cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
  "$ROOT/tests/test_wzbz_legacy_ota.c" -o "$OUT_WZBZ_OTA"
"$OUT_WZBZ_OTA"

cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic \
  -I "$ROOT" "$ROOT/wzbz_storage.c" \
  "$ROOT/tests/storage_stubs/flash_stub.c" "$ROOT/tests/test_wzbz_storage.c" \
  -o "$OUT_WZBZ_STORAGE"
"$OUT_WZBZ_STORAGE"

cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic \
  -I "$ROOT/tests/stubs" -I "$ROOT" \
  "$ROOT/wzbz_scene_ui.c" "$ROOT/tests/test_wzbz_scene_ui.c" \
  -o "$OUT_WZBZ_SCENE"
"$OUT_WZBZ_SCENE"

cc -std=c99 -O2 -Wall -Wextra -Werror -pedantic \
  -DWZBZ_HOST_TEST -DWZBZ_CMD_OUT_DP_H=5 -DWZBZ_OTA_CMD_OUT_DP_H=7 \
  -I "$ROOT/tests/wzbz_compat_stubs" -I "$ROOT/tests" -I "$ROOT" \
  "$ROOT/wzbz_compat.c" "$ROOT/wzbz_storage.c" "$ROOT/wzbz_scene_ui.c" \
  "$ROOT/reference_calendar.c" "$ROOT/tests/storage_stubs/flash_stub.c" \
  "$ROOT/tests/test_wzbz_compat.c" -o "$OUT_WZBZ_COMPAT"
"$OUT_WZBZ_COMPAT"
