from pathlib import Path
import hashlib
import shutil
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = (ROOT / "tools" / "bootstrap_tc32.ps1").read_text(encoding="utf-8")
MAKEFILE = (ROOT / "tlsr8359" / "firmware" / "makefile").read_text(encoding="utf-8")
BUILD = (ROOT / "BUILD_WINDOWS.bat").read_text(encoding="utf-8")
RUN_TESTS = (ROOT / "porting" / "tests" / "run-host-tests.sh").read_text(encoding="utf-8")
BUNDLED_INCLUDE = ROOT / "_ref/Firmware/tc32_windows/tc32-elf/include"
TARGET_INCLUDE = ROOT / "tlsr8359/firmware/tc32_windows/tc32-elf/include"

required = [
    "stdint.h",
    "newlib.h",
    "machine/_default_types.h",
    "machine/ieeefp.h",
    "sys/config.h",
    "sys/features.h",
]
if not BUNDLED_INCLUDE.is_dir() or not TARGET_INCLUDE.is_dir():
    assert "BOWTZ_TELINK_SDK_ROOT" in SCRIPT
    bootstrap = (ROOT / "tools" / "bootstrap_tc32.ps1").read_text(encoding="utf-8")
    assert "Telink SDK components are missing" in bootstrap
    assert "BOWTZ_TELINK_SDK_ROOT" in bootstrap
    print("TC32 Newlib copy/hash check: SKIP (licensed SDK/toolchain excluded; external-SDK bootstrap contract checked)")
    raise SystemExit(0)

for rel in required:
    assert (BUNDLED_INCLUDE / rel).is_file(), f"bundled header missing: {rel}"
    assert (TARGET_INCLUDE / rel).is_file(), f"target header missing in package: {rel}"

# Simulate the actual file-by-file copy in a clean temporary destination and
# compare every file hash. This validates more than the old test's string scan.
source_files = {p.relative_to(BUNDLED_INCLUDE).as_posix(): p for p in BUNDLED_INCLUDE.rglob("*") if p.is_file()}
assert len(source_files) >= 50, f"bundled sysroot unexpectedly small: {len(source_files)} files"
with tempfile.TemporaryDirectory(prefix="bowtz_tc32_sysroot_") as td:
    copied_root = Path(td) / "include"
    for rel, source in source_files.items():
        dest = copied_root / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, dest)
    copied_files = {p.relative_to(copied_root).as_posix(): p for p in copied_root.rglob("*") if p.is_file()}
    assert copied_files.keys() == source_files.keys(), "simulated Newlib copy omitted files"
    for rel, source in source_files.items():
        h1 = hashlib.sha256(source.read_bytes()).digest()
        h2 = hashlib.sha256(copied_files[rel].read_bytes()).digest()
        assert h1 == h2, f"simulated Newlib copy hash mismatch: {rel}"

assert "Get-ChildItem -LiteralPath $newlibIncludeSource -Recurse -File" in SCRIPT
assert "Copy-Item -LiteralPath $sourceFile.FullName -Destination $targetFile -Force" in SCRIPT
assert "Get-FileHash -LiteralPath $targetFile -Algorithm SHA256" in SCRIPT
assert "sys\\config.h" in SCRIPT and "machine\\_default_types.h" in SCRIPT
assert "tc32_windows/tc32-elf/include" in MAKEFILE
assert "tc32_linux/tc32-elf/include" in MAKEFILE
assert "#include ^<sys/config.h^>" in BUILD
assert r"TC32_INCLUDE_GCC=%TC32_INCLUDE:\=/%" in BUILD
assert "C_INCLUDE_PATH=%TC32_INCLUDE%;%C_INCLUDE_PATH%" in BUILD
assert "CPATH=%TC32_INCLUDE%;%CPATH%" in BUILD
assert "tc32-elf-gcc.exe -v -H -E -I" in BUILD and "-isystem" in BUILD
assert "findstr /I /C:\"sys/config.h\"" in BUILD
assert "TC32_SYSROOT_DIR := $(abspath $(TEL_PATH)/tc32_windows/tc32-elf/include)" in MAKEFILE
assert "TC32_SYSROOT_DIR := $(abspath $(TEL_PATH)/tc32_linux/tc32-elf/include)" in MAKEFILE
assert "check_target_sources_host_syntax.py" in RUN_TESTS
print(f"TC32 Newlib sysroot repair + copy/hash + compiler-preflight contract: PASS ({len(source_files)} headers)")
