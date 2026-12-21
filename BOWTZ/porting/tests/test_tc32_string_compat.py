#!/usr/bin/env python3
"""Guard against mixing newlib string.h with Telink common/string.h."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
source = root / "inktag_telink_ble.c"
lines = [line.strip() for line in source.read_text(encoding="utf-8").splitlines()]
assert '#include "tl_common.h"' in lines, "Telink SDK string declarations must remain available"
assert '#include <string.h>' not in lines, (
    "Do not mix newlib <string.h> with Telink common/string.h in this "
    "translation unit: TC32 declares different string-length parameter types"
)
print("TC32/Telink string header compatibility test: PASS")
