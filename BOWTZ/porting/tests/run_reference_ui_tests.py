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
base=[GCC,'-std=c99','-O2','-Wall','-Wextra','-Werror']
exe=OUT/'reference_ui.exe'
run(base+['-I'+str(PORT/'tests/stubs'),'-I'+str(PORT),PORT/'reference_ui.c',PORT/'reference_calendar.c',PORT/'tests/test_reference_ui.c','-o',exe])
run([exe,OUT/'reference'])
for year,month,day,week in [(2026,8,31,1),(2027,2,1,1),(2026,2,17,0),(2025,7,25,1),(2033,12,22,1),(2099,12,31,6)]:
    run([exe,OUT/f'{year}-{month:02d}-{day:02d}',year,month,day,1439,week])
with tempfile.TemporaryDirectory(prefix='bowtz-ui-') as temp:
    stage=Path(temp)
    for name in ['epd.c','epd_uc8176.c','epd.h','epd_calendar.c','epd_calendar.h']:
        shutil.copy2(SRC/name,stage/name)
    (stage/'tl_common.h').write_text('#include <string.h>\n#define RAM\n')
    (stage/'main.h').write_text('#define EPD_CS 1u\n#define EPD_RESET 2u\n#define EPD_BUSY 3u\n#define CLOCK_16M_SYS_TIMER_CLK_1MS 1u\n')
    (stage/'drivers.h').write_text('void WaitMs(unsigned);\nunsigned clock_time(void);\nint gpio_read(unsigned);\nvoid gpio_write(unsigned,unsigned);\n')
    (stage/'epd_spi.h').write_text('#include <stdint.h>\nvoid EPD_init(void);\nvoid EPD_WriteCmd(uint8_t);\nvoid EPD_WriteData(uint8_t);\nvoid EPD_SPI_Write(uint8_t);\n#define EPD_ENABLE_WRITE_DATA() ((void)0)\n')
    (stage/'stack/ble').mkdir(parents=True);(stage/'stack/ble/ble.h').write_text('')
    for partial in (0,1):
        clock_exe=OUT/f'clock_refresh_{partial}.exe'
        run(base+['-DBOWTZ_CLOCK_PARTIAL_REFRESH='+str(partial),'-I'+str(stage),'-I'+str(PORT),stage/'epd.c',stage/'epd_uc8176.c',stage/'epd_calendar.c',PORT/'reference_ui.c',PORT/'reference_calendar.c',PORT/'tests/test_reference_clock_refresh.c','-o',clock_exe])
        run([clock_exe])
    adapter=(SRC/'inktag_telink_ble.c').read_text(encoding='utf-8')
    functions=[]
    for name in ['void inktag_telink_ble_connect(void)','uint8_t inktag_telink_auto_refresh_held(void)','void inktag_telink_ble_disconnect(void)']:
        start=adapter.index(name);end=adapter.index('\n}',start)+2;functions.append(adapter[start:end])
    policy=stage/'ble_policy.c'
    policy.write_text('''#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include "inktag_protocol_v2.h"
static uint8_t m_display_mode,m_display_auto_refresh_hold,m_connect_mode_guard_armed;
static uint32_t m_connect_mode_guard_deadline;
#define CLOCK_SYS_CLOCK_1S 16000000u
#define INKTAG_CONNECT_MODE_GUARD_US (10u*CLOCK_SYS_CLOCK_1S)
static uint8_t first_draw_pending,force_refresh_flag,m_led_test_active,m_indicator_active,m_indicator_is_on,m_indicator_pulses_remaining,m_disconnect_pending,my_EPD_BLE_CCC[2],m_display_completion;
static uint32_t clock_time(void) {return 100u;}
static void bowtz_rgb_led_all_off(void) {}
static void inktag_display_completion_reset(void *p) {(void)p;}
'''+ '\n'.join(functions)+'''
int main(void) {
 uint8_t modes[]={INKTAG_DISPLAY_MODE_CLOCK,INKTAG_DISPLAY_MODE_CALENDAR,INKTAG_DISPLAY_MODE_CLEAR,INKTAG_DISPLAY_MODE_DIRECT_IMAGE};unsigned i;
 for(i=0;i<4;++i) {
  m_display_mode=modes[i];first_draw_pending=1;force_refresh_flag=1;
  inktag_telink_ble_connect();assert(inktag_telink_auto_refresh_held());assert(!first_draw_pending && !force_refresh_flag);
  inktag_telink_ble_disconnect();assert(m_display_mode==modes[i]);assert(inktag_telink_auto_refresh_held()==(i>=2));assert(!force_refresh_flag);
 }
 puts("Actual BLE callbacks: clock/calendar resume; clear/image/info hold; no forced redraw: PASS");return 0;
}
''',encoding='utf-8')
    ble_exe=OUT/'ble_policy.exe'
    run(base+['-I'+str(SRC),policy,'-o',ble_exe]);run([ble_exe])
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
