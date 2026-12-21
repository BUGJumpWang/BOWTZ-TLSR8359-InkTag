#!/usr/bin/env python3
"""Compile and exercise the production Flash identity/settings code."""
from pathlib import Path
import os,shutil,subprocess,tempfile

ROOT=Path(__file__).resolve().parents[3]
PORT=ROOT/'BOWTZ/porting'
SRC=ROOT/'BOWTZ/tlsr8359/firmware/src'
GCC=os.environ.get('CC') or shutil.which('gcc') or next((str(p) for p in [Path('C:/msys64/ucrt64/bin/gcc.exe'),Path('C:/msys64/mingw64/bin/gcc.exe')] if p.exists()),None)
if not GCC:raise SystemExit('Host GCC is required')
env=os.environ.copy();env['PATH']=str(Path(GCC).parent)+os.pathsep+env['PATH']
with tempfile.TemporaryDirectory(prefix='bowtz-identity-') as tmp:
    stage=Path(tmp);(stage/'vendor/common').mkdir(parents=True);(stage/'drivers/8258').mkdir(parents=True)
    for name in ['flash.c','flash.h']:shutil.copy2(PORT/name,stage/name)
    (stage/'tl_common.h').write_text('#include <string.h>\n#define RAM\n')
    (stage/'main.h').write_text('')
    (stage/'drivers.h').write_text('''#pragma once
#include <stdint.h>
void flash_read_page(unsigned long,unsigned long,unsigned char *);
void flash_write_page(unsigned long,unsigned long,unsigned char *);
void flash_erase_sector(unsigned long);
''')
    (stage/'vendor/common/user_config.h').write_text('')
    (stage/'app_config.h').write_text('')
    (stage/'drivers/8258/gpio_8258.h').write_text('')
    exe=stage/'identity.exe'
    cmd=[GCC,'-std=c99','-O2','-Wall','-Wextra','-Werror','-I'+str(stage),str(stage/'flash.c'),str(PORT/'tests/test_ble_identity_persistence.c'),'-o',str(exe)]
    subprocess.run(cmd,check=True,env=env)
    subprocess.run([str(exe)],check=True,env=env)
print('BLE identity persistence host test: PASS')
