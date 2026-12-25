from pathlib import Path
import os
import shutil
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
gcc=os.environ.get('CC') or shutil.which('gcc') or next((path for path in (Path('C:/msys64/ucrt64/bin/gcc.exe'),Path('C:/msys64/mingw64/bin/gcc.exe')) if path.exists()),None)
if not gcc: raise SystemExit('Host gcc required')
source=r'''#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "ota.h"
#include "stack/ble/service/ble_ll_ota.h"

void bowtz_ota_start_callback(void);
void bowtz_ota_result_callback(int);
uint8_t ota_started;
uint8_t epd_update_state;
static uint32_t ticks;
static uint32_t configured_alt;
static int configured_k;
static unsigned clears,timeouts,start_reg,result_reg,ui_begins,recovery_begins,speeds,reboots,errors;
static uint8_t marker,store_ok=1u;
uint32_t ota_program_offset=0x40000u;
static uint8_t flash[0x80000];
void flash_read_page(unsigned long addr,unsigned long n,uint8_t *out)
{
    assert(addr+n<=sizeof(flash));memcpy(out,flash+addr,n);
}
uint32_t clock_time(void) {return ticks;}
void start_reboot(void) {++reboots;}
void bls_pm_setSuspendMask(unsigned mask) {(void)mask;}
void ble_set_connection_speed(uint16_t speed) {assert(speed==6u);++speeds;}
uint8_t bowtz_ota_recovery_marker_load(void) {return marker;}
uint8_t bowtz_ota_recovery_marker_store(uint8_t active) {if(!store_ok)return 0u;marker=active;return 1u;}
void inktag_ota_ui_begin(void) {++ui_begins;}
void inktag_ota_ui_recovery_start(void) {++recovery_begins;}
void inktag_ota_ui_result(int result) {assert(result==OTA_PACKET_LOSS);++errors;}
void bls_ota_set_fwSize_and_fwBootAddr(int size,int address) {configured_k=size;configured_alt=(uint32_t)address;}
void bls_ota_clearNewFwDataArea(void) {++clears;}
void bls_ota_setTimeout(uint32_t timeout) {assert(timeout==180000000u);++timeouts;}
void bls_ota_registerStartCmdCb(ota_startCb_t callback) {assert(callback==bowtz_ota_start_callback);++start_reg;}
void bls_ota_registerResultIndicateCb(ota_resIndicateCb_t callback) {assert(callback==bowtz_ota_result_callback);++result_reg;}

static void pack_test_image(uint32_t base)
{
    uint32_t crc;
    extern uint32_t inktag_crc32_update(uint32_t,const uint8_t *,uint16_t);
    memcpy(flash+base+8,"KNLT",4);
    flash[base+24]=64u;
    crc=~inktag_crc32_update(0xffffffffu,flash+base,64u);
    for (unsigned j=0u;j<4u;++j) flash[base+64u+j]=(uint8_t)(crc>>(24u-8u*j));
}

int main(void)
{
    uint32_t size,crc;
    pack_test_image(0u);pack_test_image(0x40000u);
    bowtz_ota_running_image(&size,&crc);
    assert(size==64u && crc!=0u);
    assert(!bowtz_ota_staged_image_valid(68u));
    flash[0x40008u]=255u;
    assert(bowtz_ota_staged_image_valid(68u));
    assert(!bowtz_ota_staged_image_valid(72u));
    flash[0x4002au]^=1u;
    assert(!bowtz_ota_staged_image_valid(68u));
    assert(flash[0x40008u]==255u && flash[8u]=='K');
    ota_program_offset=0x78000u;
    assert(!bowtz_ota_staged_image_valid(68u));
    bowtz_ota_configure_early();
    assert(configured_k==192 && configured_alt==0x40000u);
    bowtz_ota_init();
    assert(clears==1u && timeouts==1u && start_reg==1u && result_reg==1u);
    marker=0u;store_ok=0u;bowtz_ota_recovery_init();
    assert(!bowtz_ota_recovery_active() && !bowtz_ota_recovery_enter() && !marker);
    store_ok=1u;assert(bowtz_ota_recovery_enter() && marker);
    assert(bowtz_ota_recovery_active() && bowtz_ota_recovery_enter());
    assert(bowtz_ota_recovery_schedule_reboot());
    epd_update_state=1u;ticks=100u;assert(!bowtz_ota_recovery_process() && !reboots);
    epd_update_state=0u;assert(!bowtz_ota_recovery_process() && !reboots);
    ticks=12800099u;assert(!bowtz_ota_recovery_process() && !reboots);
    ticks=12800100u;assert(bowtz_ota_recovery_process() && reboots==1u);

    bowtz_ota_start_callback();
    assert(ota_started && recovery_begins==1u && !ui_begins && speeds==1u);
    assert(bowtz_ota_recovery_transfer_started() && !marker);
    assert(bowtz_ota_recovery_active());
    bowtz_ota_result_callback(OTA_PACKET_LOSS);
    assert(!ota_started && errors==1u);
    assert(!bowtz_ota_recovery_process() && marker && bowtz_ota_recovery_active());

    marker=0u;bowtz_ota_recovery_init();
    assert(!bowtz_ota_recovery_active());
    bowtz_ota_start_callback();
    assert(ota_started && ui_begins==1u);
    bowtz_ota_result_callback(OTA_SUCCESS);
    assert(ota_started);
    puts("Recovery OTA handoff: persistent role, delayed reboot, full Telink dual-bank map and failure restoration: PASS");
    return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='bowtz-ota-recovery-') as temporary:
    stage=Path(temporary)
    (stage/'drivers/8258').mkdir(parents=True)
    (stage/'stack/ble/service').mkdir(parents=True)
    shutil.copy2(root/'ota.c',stage/'ota.c')
    shutil.copy2(root/'ota.h',stage/'ota.h')
    (stage/'tl_common.h').write_text('#include <stdint.h>\n#define RAM\n#define _attribute_ram_code_\n')
    (stage/'main.h').write_text('#include <stdint.h>\n#include "epd.h"\n#include "drivers.h"\n#include "flash.h"\n#define CLOCK_16M_SYS_TIMER_CLK_1MS 16000u\n#define CLOCK_16M_SYS_TIMER_CLK_1S 16000000u\n#define SUSPEND_DISABLE 0u\n')
    (stage/'drivers.h').write_text('#include <stdint.h>\nuint32_t clock_time(void);\n')
    (stage/'epd.h').write_text('#include <stdint.h>\nextern uint8_t epd_update_state;\n')
    (stage/'flash.h').write_text('#include <stdint.h>\nvoid flash_read_page(unsigned long,unsigned long,uint8_t *);\nuint8_t bowtz_ota_recovery_marker_load(void);\nuint8_t bowtz_ota_recovery_marker_store(uint8_t);\n')
    (stage/'drivers/8258/pm.h').write_text('void start_reboot(void);\n')
    (stage/'stack/ble/ble.h').write_text('void bls_pm_setSuspendMask(unsigned);\n')
    (stage/'stack/ble/service/ble_ll_ota.h').write_text('#include <stdint.h>\n#define OTA_SUCCESS 0\n#define OTA_PACKET_LOSS 1\nextern uint32_t ota_program_offset;\ntypedef void (*ota_startCb_t)(void);\ntypedef void (*ota_resIndicateCb_t)(int);\nvoid bls_ota_set_fwSize_and_fwBootAddr(int,int);\nvoid bls_ota_clearNewFwDataArea(void);\nvoid bls_ota_setTimeout(uint32_t);\nvoid bls_ota_registerStartCmdCb(ota_startCb_t);\nvoid bls_ota_registerResultIndicateCb(ota_resIndicateCb_t);\n')
    (stage/'ble.h').write_text('#include <stdint.h>\nvoid ble_set_connection_speed(uint16_t);\n')
    (stage/'inktag_ota_ui.h').write_text('#include <stdint.h>\nvoid inktag_ota_ui_begin(void);\nvoid inktag_ota_ui_recovery_start(void);\nvoid inktag_ota_ui_result(int);\n')
    harness=stage/'test.c';harness.write_text(source)
    binary=stage/'test.exe'
    common=root/'upstream/ink-tag-nrf52811/firmware/common'
    result=subprocess.run([gcc,'-std=c99','-O2','-Wall','-Wextra','-Werror','-I'+str(stage),
                           '-I'+str(common/'protocol'),'-I'+str(common/'epd'),str(harness),str(stage/'ota.c'),
                           str(common/'protocol/inktag_protocol_core.c'),'-o',str(binary)],capture_output=True,text=True)
    if result.returncode: raise SystemExit(result.stdout+result.stderr)
    run=subprocess.run([str(binary)],capture_output=True,text=True)
    if run.returncode: raise SystemExit(run.stdout+run.stderr)
    print(run.stdout,end='')
