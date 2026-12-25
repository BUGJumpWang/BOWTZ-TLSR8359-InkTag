import importlib.util
import tempfile
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "apply_overlay.py"
spec = importlib.util.spec_from_file_location("apply_overlay_restore", SCRIPT)
module = importlib.util.module_from_spec(spec)
assert spec and spec.loader
spec.loader.exec_module(module)

assert "time.c" in module.BASELINE_RESTORE_FILES

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    src = root / "src"
    src.mkdir()

    for name in module.BASELINE_RESTORE_FILES:
        target = src / name
        original = f"ORIGINAL {name}\n"
        target.write_text(f"PATCHED {name}\n", encoding="utf-8")
        target.with_suffix(target.suffix + ".inktag-backup").write_text(
            original, encoding="utf-8"
        )

    project = src / "project.mk"
    project.write_text(
        "OBJS += \\\n"
        "$(OUT_PATH)/app.o \\\n"
        "$(OUT_PATH)/inktag_protocol_core.o \\\n"
        "$(OUT_PATH)/inktag_packbits.o \\\n"
        "$(OUT_PATH)/inktag_ble_identity.o \\\n"
        "$(OUT_PATH)/inktag_telink_ble.o \\\n"
        "$(OUT_PATH)/inktag_display_completion.o \\\n"
        "$(OUT_PATH)/bowtz_rgb_led.o \\\n"
        "$(OUT_PATH)/epd_calendar.o \\\n"
        "$(OUT_PATH)/main.o\n",
        encoding="utf-8",
    )

    module.restore_v1_baseline(src, dry_run=False)

    for name in module.BASELINE_RESTORE_FILES:
        assert (src / name).read_text(encoding="utf-8") == f"ORIGINAL {name}\n"

    cleaned = project.read_text(encoding="utf-8")
    assert "$(OUT_PATH)/app.o \\\n" in cleaned
    assert "$(OUT_PATH)/main.o\n" in cleaned
    for basename in module.PORT_OBJECT_BASENAMES:
        assert basename not in cleaned

with tempfile.TemporaryDirectory() as tmp:
    src = Path(tmp)
    target = src / "app.c"
    target.write_text('#include "inktag_telink_ble.h"\n', encoding="utf-8")
    try:
        module.restore_baseline_files(src, dry_run=False)
    except FileNotFoundError:
        pass
    except RuntimeError as exc:
        assert "baseline backup is missing" in str(exc)
    else:
        raise AssertionError("missing backup must not silently keep a patched source")

print("BOWTZ v1.1.1 clean-baseline restore tests: PASS")
