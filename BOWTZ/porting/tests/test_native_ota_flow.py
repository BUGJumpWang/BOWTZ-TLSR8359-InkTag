"""Use the real uploader framing and app OTA checks with a modeled Telink SDK."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

here = Path(__file__).resolve().parent
port = here.parent
bowtz = port.parent
src = bowtz / 'tlsr8359/firmware/src'
common = port / 'upstream/ink-tag-nrf52811/firmware/common'
node = shutil.which('node')
if not node:
    raise SystemExit('Node.js is required for native OTA interoperability tests')
gcc = os.environ.get('CC') or shutil.which('gcc')
if not gcc:
    raise SystemExit('Host GCC required')

emit = r'''
import fs from 'node:fs';
import {pathToFileURL} from 'node:url';
const [mod,path,output] = process.argv.slice(1);
const {crc32,sendNativeBin,MAX_BIN} = await import(pathToFileURL(mod));
if (!fs.existsSync(path)) {
  const data=new Uint8Array(MAX_BIN).fill(0xaa), head=new DataView(data.buffer);
  data[6]=0;
  head.setUint32(8,0x544c4e4b,true);
  head.setUint32(24,data.length-4,true);
  head.setUint32(data.length-4,crc32(data.subarray(0,-4)),false);
  fs.writeFileSync(path,data);
}
const frames=[];
await sendNativeBin({connected:()=>true, barrier:async()=>{},
  write:async f=>frames.push(Buffer.of(f.length),Buffer.from(f))},
  new Uint8Array(fs.readFileSync(path)));
fs.writeFileSync(output,Buffer.concat(frames));
'''

with tempfile.TemporaryDirectory(prefix='bowtz-native-flow-') as tmp:
    stage = Path(tmp)
    for name in ['ota.c', 'ota.h', 'inktag_ota_ui.c', 'inktag_ota_ui.h',
                 'inktag_ota_progress.c', 'inktag_ota_progress.h']:
        shutil.copy2(src / name, stage / name)
    shutil.copytree(here / 'ota_stubs', stage, dirs_exist_ok=True)
    (stage / 'epd.h').write_text('''#include <stdint.h>
extern uint8_t epd_update_state;
uint8_t epd_state_handler(void);
void epd_invalidate_reference_frame(void);
void epd_ota_recovery_display(void);
void epd_ota_display(uint32_t,uint32_t,uint8_t,uint8_t);
void epd_ota_display_text(uint32_t,uint32_t,uint8_t,const char *);
''')
    (stage / 'tl_common.h').write_text('#include <stdint.h>\n#define RAM\n#define _attribute_ram_code_\n')
    (stage / 'main.h').write_text('''#include <stdint.h>
#include "epd.h"
#define CLOCK_16M_SYS_TIMER_CLK_1MS 16000u
#define CLOCK_16M_SYS_TIMER_CLK_1S 16000000u
#define SUSPEND_DISABLE 0u
uint32_t clock_time(void);
void flash_read_page(unsigned long, unsigned long, uint8_t *);
uint8_t bowtz_ota_recovery_marker_load(void);
uint8_t bowtz_ota_recovery_marker_store(uint8_t);
''')
    (stage / 'drivers/8258').mkdir(parents=True)
    (stage / 'drivers/8258/pm.h').write_text('void start_reboot(void);\n')
    with (stage / 'stack/ble/service/ble_ll_ota.h').open('a') as header:
        header.write('''
extern uint32_t ota_program_offset;
typedef void (*ota_startCb_t)(void);
typedef void (*ota_resIndicateCb_t)(int);
void bls_ota_set_fwSize_and_fwBootAddr(int,int);
void bls_ota_clearNewFwDataArea(void);
void bls_ota_setTimeout(uint32_t);
void bls_ota_registerStartCmdCb(ota_startCb_t);
void bls_ota_registerResultIndicateCb(ota_resIndicateCb_t);
''')
    (stage / 'stack/ble/ble.h').write_text('void bls_pm_setSuspendMask(unsigned);\nuint32_t clock_time(void);\n')
    (stage / 'ble.h').write_text('void ble_set_connection_speed(uint16_t);\n')
    exe = stage / 'ota-flow.exe'
    subprocess.run([gcc, '-O2', '-std=c99', '-Wall', '-Wextra', '-Werror', '-I', stage,
                    '-I', common / 'protocol', '-I', common / 'epd',
                    here / 'test_native_ota_flow.c', stage / 'ota.c', stage / 'inktag_ota_ui.c',
                    stage / 'inktag_ota_progress.c', common / 'protocol/inktag_protocol_core.c',
                    '-o', exe], check=True)
    paths = [stage / 'capacity-test.bin']
    release = bowtz / 'release/v5.3.7/BOWTZ_InkTag_v5.3.7.bin'
    if release.is_file():
        paths.append(release)
    for path in paths:
        frames = stage / 'att.bin'
        subprocess.run([node, '--input-type=module', '-e', emit,
                        bowtz / 'ota_uploader/protocol.mjs', path, frames], check=True)
        for bank in ['0', '0x40000']:
            for crc_error in ['0', '1']:
                subprocess.run([exe, path, frames, bank, crc_error], check=True)
