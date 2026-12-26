#!/usr/bin/env python3
"""Run InkTag gallery wire tests against the real store on simulated NOR."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
PORT = HERE.parent
ACTIVE = PORT.parent / "tlsr8359" / "firmware" / "src"


def main():
    cc = os.environ.get("CC") or shutil.which("cc") or shutil.which("gcc")
    if not cc:
        raise SystemExit("Set CC to a native C99 compiler to run gallery tests")
    for ext in (".c", ".h"):
        name = "inktag_gallery" + ext
        assert (PORT / name).read_bytes() == (ACTIVE / name).read_bytes(), f"Mirror differs: {name}"

    with tempfile.TemporaryDirectory(prefix="inktag-gallery-") as temp:
        stage = Path(temp)
        stub = stage / "drivers" / "8258" / "flash.h"
        stub.parent.mkdir(parents=True)
        stub.write_text("""
void flash_read_mid(unsigned char *);
void flash_read_page(unsigned long, unsigned long, unsigned char *);
void flash_write_page(unsigned long, unsigned long, unsigned char *);
void flash_erase_sector(unsigned long);
""", encoding="ascii")
        for on in (0, 1):
            exe = stage / (f"gallery_{on}" + (".exe" if os.name == "nt" else ""))
            defines = [f"-DTEST_ENABLE={on}"]
            if on:
                defines += ["-DBOWTZ_GALLERY_STORE_ENABLE=1",
                            "-DBOWTZ_GALLERY_EXPECTED_JEDEC=0xc86013"]
            subprocess.run([cc, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror",
                            *defines, "-I", str(ACTIVE), "-I", str(stage),
                            *(str(ACTIVE / (source + ".c")) for source in
                              ("inktag_gallery", "bowtz_gallery_store",
                               "inktag_packbits", "inktag_protocol_core")),
                            str(HERE / "test_inktag_gallery.c"), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
            print(f"[PASS] InkTag gallery protocol (storage {'opt-in' if on else 'default off'})")


if __name__ == "__main__":
    main()
