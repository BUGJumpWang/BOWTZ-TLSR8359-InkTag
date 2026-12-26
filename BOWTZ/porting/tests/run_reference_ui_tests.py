#!/usr/bin/env python3
"""Compile and exercise production C rendering/refresh code on the host."""
from pathlib import Path
import os,shutil,subprocess,sys,tempfile,re,datetime as dt,random
ROOT=Path(__file__).resolve().parents[3]
PORT=ROOT/'BOWTZ/porting'
SRC=ROOT/'BOWTZ/tlsr8359/firmware/src'
OUT=ROOT/'.local/ui-tests'
OUT.mkdir(parents=True,exist_ok=True)
GCC=os.environ.get('CC') or shutil.which('gcc') or next((str(p) for p in [Path('C:/msys64/ucrt64/bin/gcc.exe'),Path('C:/msys64/mingw64/bin/gcc.exe')] if p.exists()),None)
if not GCC:raise SystemExit('Host gcc required')
env=os.environ.copy();env['PATH']=str(Path(GCC).parent)+os.pathsep+env['PATH']
def run(cmd,**kwargs):
    return subprocess.run([str(x) for x in cmd],env=env,check=True,**kwargs)
fw_version=re.findall(r'^#define (FW_VERSION_(?:MAJOR|MINOR|PATCH)) (\d+)$',(SRC/'main.h').read_text(encoding='utf-8'),re.M)
assert len(fw_version)==3
base=[GCC,'-std=c99','-O2','-Wall','-Wextra','-Werror']+[f'-D{k}={v}' for k,v in fw_version]
exe=OUT/'reference_ui.exe'
run(base+['-I'+str(PORT/'tests/stubs'),'-I'+str(PORT),PORT/'reference_ui.c',PORT/'reference_calendar.c',PORT/'tests/test_reference_ui.c','-o',exe])
run([exe,OUT/'reference'])
for year,month,day,week in [(2026,8,31,1),(2027,2,1,1),(2026,2,17,0),(2025,7,25,1),(2033,12,22,1),(2099,12,31,6)]:
    run([exe,OUT/f'{year}-{month:02d}-{day:02d}',year,month,day,1439,week])
with tempfile.TemporaryDirectory(prefix='bowtz-ui-') as temp:
    stage=Path(temp)
    for name in ['epd.c','epd_uc8176.c','epd.h','epd_calendar.c','epd_calendar.h']:
        shutil.copy2(SRC/name,stage/name)
    (stage/'flash.h').write_text('\n'.join(['#include <stdint.h>','uint8_t bowtz_voltage_checkpoint_load(uint32_t*,uint16_t*);','uint8_t bowtz_voltage_checkpoint_store(uint32_t,uint16_t);'])+'\n')
    app=(SRC/'app.c').read_text(encoding='utf-8')
    start=app.index('void main_loop(void)');end=app.index('\n}',start)+2
    (stage/'app_scheduler_impl.h').write_text(app[start:end]+'\n',encoding='utf-8')
    (stage/'tl_common.h').write_text('#include <string.h>\n#define RAM\n')
    (stage/'main.h').write_text('#define EPD_CS 1u\n#define EPD_RESET 2u\n#define EPD_BUSY 3u\n#define EPD_MOSI 4u\n#define EPD_CLK 5u\n#define PM_PIN_PULLUP_1M 1u\n#define PM_PIN_PULLDOWN_100K 2u\n#define CLOCK_16M_SYS_TIMER_CLK_1MS 1u\n')
    (stage/'drivers.h').write_text('#define WaitUs(us) ((void)0)\nint gpio_is_output_en(unsigned);\nvoid gpio_set_output_en(unsigned,unsigned);\nvoid gpio_set_input_en(unsigned,unsigned);\nvoid gpio_setup_up_down_resistor(unsigned,unsigned);\nvoid WaitMs(unsigned);\nunsigned clock_time(void);\nint gpio_read(unsigned);\nvoid gpio_write(unsigned,unsigned);\n')
    (stage/'epd_spi.h').write_text('#include <stdint.h>\nvoid EPD_init(void);\nvoid EPD_WriteCmd(uint8_t);\nvoid EPD_WriteData(uint8_t);\nvoid EPD_SPI_Write(uint8_t);\n#define EPD_ENABLE_WRITE_CMD() ((void)0)\n#define EPD_ENABLE_WRITE_DATA() ((void)0)\n')
    (stage/'stack/ble').mkdir(parents=True);(stage/'stack/ble/ble.h').write_text('')
    for partial in (0,1):
        clock_exe=OUT/f'clock_refresh_{partial}.exe'
        run(base+['-DBOWTZ_CLOCK_PARTIAL_REFRESH='+str(partial),'-I'+str(stage),'-I'+str(PORT),stage/'epd.c',stage/'epd_uc8176.c',stage/'epd_calendar.c',PORT/'reference_ui.c',PORT/'reference_calendar.c',PORT/'tests/test_reference_clock_refresh.c','-o',clock_exe])
        run([clock_exe])
    adapter=(SRC/'inktag_telink_ble.c').read_text(encoding='utf-8')
    ble=(SRC/'ble.c').read_text(encoding='utf-8')
    functions=[]
    for source, names in [(adapter, ['static uint8_t inktag_send_packet(',
                                     'uint8_t inktag_telink_hello_pending(void)',
                                     'static void inktag_process_hello(void)',
                                     'int inktag_telink_ble_write(',
                                     'void inktag_telink_ble_connect(void)',
                                     'uint8_t inktag_telink_auto_refresh_held(void)',
                                     'void inktag_telink_ble_disconnect(void)',
                                     'static uint8_t inktag_native_page_request_is_guarded(',
                                     'static void inktag_process_pending_packet(void)',
                                     'void inktag_telink_ble_process(void)']),
                          (ble, ['void ble_note_handshake_complete(void)', 'void blt_pm_proc(void)'])]:
        for name in names:
            start=source.index(name);end=source.index('\n}',start)+2
            functions.append(source[start:end])
    constants=re.findall(r'^#define INKTAG_(?:HELLO_\w+|CONNECT_MODE_GUARD_US|NATIVE_PAGE_INTENT_TICKS|TELINK_MAX_PACKET|TELINK_HEADER_SIZE) .+$',adapter,re.M)
    (stage/'ble_policy_impl.h').write_text('\n'.join(constants+functions)+'\n',encoding='utf-8')
    common=PORT/'upstream/ink-tag-nrf52811/firmware/common'
    ble_exe=OUT/'ble_policy.exe'
    run(base+['-I'+str(stage),'-I'+str(common/'protocol'),'-I'+str(common/'epd'),
              PORT/'tests/test_inktag_first_hello.c',common/'protocol/inktag_protocol_core.c','-o',ble_exe])
    run([ble_exe])
if '--calendar-oracle' in sys.argv:
    sys.path.insert(0,str(ROOT/'.local/build-deps'))
    from lunar_python import Solar
    random.seed(8359)
    dates={dt.date(y,m,d) for y in range(2000,2100) for m in range(1,13) for d in [1,15,28]}
    dates|={dt.date(2000,1,1)+dt.timedelta(days=random.randrange(36525)) for _ in range(1000)}
    dates=sorted(dates)
    payload=''.join(f'{d.year} {d.month} {d.day}\n' for d in dates)
    result=run([exe,'--dates'],input=payload,text=True,capture_output=True)
    lines=result.stdout.splitlines();assert len(lines)==len(dates)
    for date,line in zip(dates,lines):
        values=list(map(int,line.split()));lunar=Solar.fromYmd(date.year,date.month,date.day).getLunar()
        expected=[(date-dt.date(1970,1,1)).days,date.year,date.month,date.day,(date.weekday()+1)%7,date.isocalendar()[1],lunar.getYear(),abs(lunar.getMonth()),lunar.getDay(),int(lunar.getMonth()<0)]
        assert values==expected,(date,values,expected)
    print(f'Calendar oracle: {len(dates)} dates, 2000..2099, Gregorian/ISO week/lunar/leap-month: PASS')
print('Reference firmware host tests: PASS')
