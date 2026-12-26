"""Host-test the native board wire format and development whitelist in both trees."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

TESTS = Path(__file__).resolve().parent
PORT = TESTS.parent
ACTIVE = PORT.parent / "tlsr8359" / "firmware" / "src"
PROTOCOL = PORT / "upstream" / "ink-tag-nrf52811" / "firmware" / "common" / "epd"
CC = os.environ.get("CC") or shutil.which("gcc") or shutil.which("cc")
if CC is None:
    raise SystemExit("A C compiler is required (set CC)")

with tempfile.TemporaryDirectory(prefix="bowtz-board-") as tmp:
    stage = Path(tmp)
    (stage / "app_config.h").write_text("#define RAM\n", encoding="utf-8")
    (stage / "tl_common.h").write_text("#include <string.h>\n",encoding="utf-8")
    for name in ("bowtz_board.h", "bowtz_board.c", "bowtz_led_pins.h", "bowtz_rgb_led.c", "epd_uc8176.c"):
        assert (PORT / name).read_text(encoding="utf-8") == (ACTIVE / name).read_text(encoding="utf-8"), name
    for kind, source in (("canonical", PORT), ("active", ACTIVE)):
        # Isolate these units; don't accidentally resolve the real active SDK/app config.
        for name in ("bowtz_board.c", "bowtz_board.h", "bowtz_rgb_led.c", "bowtz_rgb_led.h", "bowtz_led_pins.h", "flash.h"):
            shutil.copyfile(source / name, stage / name)
        for dev in (0, 1):
            exe = stage / f"test-{kind}-{dev}.exe"
            subprocess.run([
                CC, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-pedantic",
                f"-DBOWTZ_BOARD_RUNTIME_LED_PINS={dev}", "-I", stage,
                "-I", TESTS / "stubs", "-I", PROTOCOL,
                stage / "bowtz_board.c", stage / "bowtz_rgb_led.c", TESTS / "test_bowtz_board.c",
                "-o", exe,
            ], check=True)
            subprocess.run([exe], check=True)
