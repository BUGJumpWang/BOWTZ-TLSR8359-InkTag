from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
source = (root / "time.c").read_text(encoding="utf-8")
overlay = (root / "apply_overlay.py").read_text(encoding="utf-8")
assert '"time.c": "time.c"' in overlay
assert '"time.c",' in overlay
assert re.search(r"time_trime\s*=\s*0\s*;", source)
assert "last_clock_increase = clock_time();" in source
assert "time_trime = 0" in source
assert "uint32_t seconds = elapsed / one_second_trimmed;" in source
assert "current_unix_time += seconds;" in source
assert "current_unix_time += 1;" not in source
assert 5000 / 16_000_000 * 86400 == 27.0
print("16 MHz timebase: zero default trim, set_time phase reset, elapsed-second catch-up: PASS")
