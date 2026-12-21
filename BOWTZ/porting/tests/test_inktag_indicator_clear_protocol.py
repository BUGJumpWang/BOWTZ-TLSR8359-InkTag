from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "inktag_telink_ble.c").read_text(encoding="utf-8")
DIAG = (ROOT / "inktag_diag_config.h").read_text(encoding="utf-8")

# The integrated BuildKit must not silently rebuild a BLE-disabled diagnostic image.
assert "#define INKTAG_DIAG_RESTORE_V1_BASELINE 0" in DIAG
assert "#define INKTAG_DIAG_DISABLE_BLE_RUNTIME 0" in DIAG

# CLEAR is the official two-byte SET_DISPLAY_MODE payload [0x03, 0x01].
mode_start = SOURCE.index("case INKTAG_CMD_SET_DISPLAY_MODE:")
mode_end = SOURCE.index("case INKTAG_CMD_DISPLAY_ACTION:", mode_start)
mode = SOURCE[mode_start:mode_end]
assert "request.payload_length == 0u" in mode
assert "request.payload[0] == INKTAG_DISPLAY_MODE_CLEAR" in mode
assert "request.payload_length != 2u || request.payload[1] != 0x01u" in mode
assert "request.payload[0] != INKTAG_DISPLAY_MODE_CLEAR" in mode
assert "request.payload_length != 1u" in mode

# Expose INDICATOR only together with the actual V2 config handlers.
assert "INKTAG_CAPABILITY_INDICATOR" in SOURCE
assert "case INKTAG_CMD_GET_INDICATOR_CONFIG:" in SOURCE
assert "case INKTAG_CMD_SET_INDICATOR_CONFIG:" in SOURCE
assert "uint8_t indicator[2] = {1u, m_indicator_policy};" in SOURCE
assert "request.payload[0] != 1u" in SOURCE
assert "request.payload[1] != 0u" in SOURCE
assert "request.payload[1] != 1u" in SOURCE
assert "request.payload[1] != 3u" in SOURCE

# LED mask constants live in the board pin header, not the function API header.
assert '#include "bowtz_led_pins.h"' in SOURCE
assert "#define BOWTZ_RGB_ALL_MASK 0x07u" in (ROOT / "bowtz_led_pins.h").read_text(encoding="utf-8")
led_pins = (ROOT / "bowtz_led_pins.h").read_text(encoding="utf-8")
assert "#define BOWTZ_RGB_RED_GPIO   GPIO_PD3" in led_pins
assert "#define BOWTZ_RGB_GREEN_GPIO GPIO_PD4" in led_pins
assert "#define BOWTZ_RGB_BLUE_GPIO  GPIO_PD2" in led_pins

# The LED capability must have an actual output backend and remain bounded.
assert "bowtz_rgb_led_set_channels(BOWTZ_RGB_ALL_MASK);" in SOURCE
assert "CLOCK_SYS_CLOCK_1S / 12u" in SOURCE
assert "m_indicator_policy == 3u && !critical" in SOURCE
assert "m_indicator_active = 0u;" in SOURCE  # off/test/disconnect paths
assert "if (opcode != INKTAG_CMD_RUN_TEST)" in SOURCE
assert "uint8_t inktag_telink_led_output_active(void)" in SOURCE
assert "return (uint8_t)(m_led_test_active || m_indicator_active);" in SOURCE

print("BOWTZ InkTag CLEAR + indicator + LED power-window regression: PASS")
