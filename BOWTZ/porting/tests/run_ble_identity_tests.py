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
    for name in ['flash.c','flash.h','ota.h','ble.h']:shutil.copy2(PORT/name,stage/name)
    ble=(SRC/'ble.c').read_text(encoding='utf-8')
    arrays=ble[ble.index('RAM uint8_t inktag_device_name_plain'):ble.index('RAM uint8_t inktag_scan_rsp')]
    setup=ble[ble.index('    const char *hex_ascii='):ble.index('////// Controller Initialization')]
    (stage/'ble_name.inc').write_text(arrays + '\nstatic void start_name(void){\n' + setup + '\n}\n')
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
    marker = 'BNM2A1B2C3'
    binary=ROOT/'BOWTZ/release/v5.3.10/BOWTZ_InkTag_v5.3.10.bin'
    if binary.exists() and shutil.which('node'):
        script="""import {readFileSync} from 'node:fs';import {pathToFileURL} from 'node:url';
const [mod,file]=process.argv.slice(1);
const {customizeBinName,findNameMarker,inspectBin}=await import(pathToFileURL(mod));
const bytes=readFileSync(file),pos=findNameMarker(bytes),updated=customizeBinName(bytes,'A1B2C3');
inspectBin(updated);process.stdout.write(Buffer.from(updated.subarray(pos,pos+10)));"""
        marker=subprocess.check_output(['node','--input-type=module','-e',script,
            ROOT/'BOWTZ/ota_uploader/protocol.mjs',binary],text=True)
        assert marker=='BNM2A1B2C3'
    subprocess.run([str(exe),marker],check=True,env=env)
print('BLE identity persistence host test: PASS')
