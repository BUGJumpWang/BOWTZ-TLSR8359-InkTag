#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
UPSTREAM="$ROOT/upstream/ink-tag-nrf52811/firmware/common"
OUT_CODEC="/tmp/inktag_v2_codec_test"
OUT_LED="/tmp/bowtz_rgb_led_test"
OUT_PROTOCOL="/tmp/inktag_protocol_core_test"
OUT_DISPLAY="/tmp/inktag_display_completion_test"
OUT_CALENDAR="/tmp/bowtz_calendar_test"

python3 -m py_compile "$ROOT/apply_overlay.py"
python3 "$ROOT/tests/test_apply_overlay.py"
python3 "$ROOT/tests/test_restore_baseline.py"
python3 "$ROOT/tests/test_tc32_string_compat.py"
python3 "$ROOT/tests/test_tc32_default_types_repair.py"
python3 "$ROOT/tests/check_target_sources_host_syntax.py"
python3 "$ROOT/tests/test_telink_stack_frame.py"
python3 "$ROOT/tests/test_ble_display_hold.py"
python3 "$ROOT/tests/test_inktag_indicator_clear_protocol.py"
python3 "$ROOT/../tools/test_ota_contract.py"
python3 "$ROOT/../tools/test_telink_ota_bin.py"
python3 "$ROOT/tests/run_reference_ui_tests.py"
python3 "$ROOT/tests/run_telemetry_tests.py"
python3 "$ROOT/tests/run_ble_identity_tests.py"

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

cc -std=c11 -O2 -Wall -Wextra -Werror -pedantic \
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
