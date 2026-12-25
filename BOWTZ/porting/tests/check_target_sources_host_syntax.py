#!/usr/bin/env python3
"""Run host-GCC syntax-only checks across every active project.mk C object.

This is a source consistency check only; it does not emulate TC32 codegen or link.
"""
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
FW = ROOT / "tlsr8359" / "firmware"
SRC = FW / "src"
SDK = ROOT / "_ref" / "Firmware"
PROJECT = SRC / "project.mk"

if not (SDK / "components" / "drivers" / "8258" / "compiler.h").is_file():
    print("[SKIP] TLSR SDK is excluded from the public repository; host tests do not compile SDK-bound translation units")
    raise SystemExit(0)

if shutil.which("cc") is None:
    print("[SKIP] host C compiler 'cc' is not available")
    raise SystemExit(0)

project_text = PROJECT.read_text(encoding="utf-8")
objects = re.findall(r"\$\(OUT_PATH\)/([A-Za-z0-9_]+)\.o", project_text)
if not objects:
    raise SystemExit("project.mk contains no C object declarations")
if len(objects) != len(set(objects)):
    raise SystemExit("project.mk contains duplicate object declarations")

missing = [name for name in objects if not (SRC / f"{name}.c").is_file()]
if missing:
    raise SystemExit("project.mk has no matching source files: " + ", ".join(missing))

# Match the release makefile's default object filter. The disabled protocol
# has its own stub-based tests, rather than enabled ATT handles in this build.
makefile = (FW / "makefile").read_text(encoding="utf-8")
if "$(filter-out $(OUT_PATH)/wzbz_%.o,$(OBJS))" in makefile:
    objects = [name for name in objects if not name.startswith("wzbz_")]

include_dirs = [
    SDK / "components",
    SRC,
    SDK / "src",
    SDK / "components" / "stack" / "ble",
    SDK / "components" / "vendor",
]
cmd_base = [
    "cc", "-std=gnu99", "-fsyntax-only", "-fshort-wchar", "-fshort-enums",
    "-funsigned-char", "-fno-builtin", "-DCHIP_TYPE=CHIP_TYPE_8258",
]
for include in include_dirs:
    cmd_base.extend(["-I", str(include)])

failed = []
for name in objects:
    source = SRC / f"{name}.c"
    result = subprocess.run(cmd_base + [str(source)], text=True,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if result.returncode:
        failed.append((name, result.stdout))
        print(f"[FAIL] {source.name}")
        print(result.stdout)
    else:
        print(f"[PASS] {source.name}")

if failed:
    raise SystemExit(f"{len(failed)} of {len(objects)} target translation units failed host syntax checks")
print(f"[HOST SYNTAX PASS] {len(objects)} active C translation units; no TC32 codegen/link implied")
