#!/usr/bin/env python3
"""Standalone gallery storage test; no BOWTZ firmware build or hardware needed."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
PORT = HERE.parent
ACTIVE = PORT.parent / "tlsr8359" / "firmware" / "src"
COMMON = PORT / "upstream" / "ink-tag-nrf52811" / "firmware" / "common"


def main():
    cc = os.environ.get("CC") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        raise SystemExit("Set CC to a C99 host compiler to run gallery tests")

    for ext in (".c", ".h"):
        name = "bowtz_gallery_store" + ext
        assert (PORT / name).read_bytes() == (ACTIVE / name).read_bytes(), f"Mirror differs: {name}"
    variants = {
        "off": [],
        "auto": ["BOWTZ_GALLERY_STORE_ENABLE=1", "TEST_MATCH=1"],
        "unsupported": ["BOWTZ_GALLERY_STORE_ENABLE=1", "BOWTZ_GALLERY_EXPECTED_JEDEC=0xab6013"],
        **{
            name: ["BOWTZ_GALLERY_STORE_ENABLE=1", f"BOWTZ_GALLERY_EXPECTED_JEDEC={jedec}",
                   "TEST_MATCH=1"]
            for name, jedec in [("gd", "0xc86013"), ("puya", "0x856013"), ("md", "0x514013")]
        },
    }
    with tempfile.TemporaryDirectory(prefix="bowtz-gallery-") as temp:
        stage = Path(temp)
        stub = stage / "drivers" / "8258" / "flash.h"
        stub.parent.mkdir(parents=True)
        stub.write_text("""
void flash_read_mid(unsigned char *);
void flash_read_page(unsigned long, unsigned long, unsigned char *);
void flash_write_page(unsigned long, unsigned long, unsigned char *);
void flash_erase_sector(unsigned long);
""", encoding="ascii")
        for variant, defines in variants.items():
            exe = stage / (variant + (".exe" if os.name == "nt" else ""))
            subprocess.run([cc, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                            *("-D" + d for d in defines), "-I", str(PORT), "-I", str(stage),
                            "-I", str(COMMON / "protocol"), "-I", str(COMMON / "epd"),
                            str(PORT / "bowtz_gallery_store.c"),
                            str(HERE / "test_bowtz_gallery_store.c"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
            print(f"[PASS] gallery storage ({variant})")


if __name__ == "__main__":
    main()
