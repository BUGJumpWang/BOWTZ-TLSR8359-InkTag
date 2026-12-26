#!/usr/bin/env python3
"""Exercise production ADC code, status encoder and GATT update on the host."""
from pathlib import Path
import os,shutil,subprocess,tempfile,importlib.util,struct

ROOT=Path(__file__).resolve().parents[3]
PORT=ROOT/'BOWTZ/porting'
SRC=ROOT/'BOWTZ/tlsr8359/firmware/src'
GCC=os.environ.get('CC') or shutil.which('gcc') or next((str(p) for p in [Path('C:/msys64/ucrt64/bin/gcc.exe'),Path('C:/msys64/mingw64/bin/gcc.exe')] if p.exists()),None)
if not GCC:raise SystemExit('Host GCC is required')
env=os.environ.copy();env['PATH']=str(Path(GCC).parent)+os.pathsep+env['PATH']
base=[GCC,'-std=c99','-O2','-Wall','-Wextra','-Werror']
def run(args,**kw):return subprocess.run([str(x) for x in args],check=True,env=env,**kw)
def function(source,signature):
    start=source.index(signature);end=source.index('\n}',start)+2
    return source[start:end]

with tempfile.TemporaryDirectory(prefix='bowtz-sensors-') as tmp:
    stage=Path(tmp)
    for name in ['battery.c','battery.h']:shutil.copy2(PORT/name,stage/name)
    (stage/'tl_common.h').write_text('#define RAM\n')
    (stage/'app_config.h').write_text('')
    (stage/'drivers.h').write_text('''#pragma once
#include <stdint.h>
#define BIT(n) (1u<<(n))
#define GPIO_PB7 0x180u
#define areg_gpio_pb_ie 0xbdu
#define ADC_MISC_CHN 4u
#define ADC_VBAT_DIVIDER_OFF 0u
#define TEMSENSORP 13u
#define TEMSENSORN 13u
#define ADC_VREF_1P2V 2u
#define RES14 3u
#define SAMPLING_CYCLES_6 1u
#define ADC_PRESCALER_1 0u
#define ADC_PRESCALER_1F8 3u
#define ADC_NORMAL_MODE 0u
extern uint8_t mock_gpio_func,mock_gpio_out,mock_gpio_oen;
#define reg_gpio_func(pin) mock_gpio_func
#define reg_gpio_out(pin) mock_gpio_out
#define reg_gpio_oen(pin) mock_gpio_oen
uint32_t clock_time(void);
int clock_time_exceed(uint32_t,unsigned);
void WaitUs(unsigned);
uint8_t analog_read(unsigned);
void analog_write(unsigned,unsigned);
void gpio_set_input_en(unsigned,unsigned);
void adc_init(void);
void adc_vbat_init(unsigned);
void adc_reset_adc_module(void);
void adc_power_on_sar_adc(unsigned);
void adc_enable_clk_24m_to_sar_adc(unsigned);
void adc_config_misc_channel_buf(uint16_t *,unsigned);
void dfifo_enable_dfifo2(void);
void dfifo_disable_dfifo2(void);
void adc_set_chn_enable_and_max_state_cnt(unsigned,unsigned);
void adc_set_state_length(unsigned,unsigned,unsigned);
void adc_set_vref_vbat_divider(unsigned);
void adc_set_ain_channel_differential_mode(unsigned,unsigned,unsigned);
void adc_set_ref_voltage(unsigned,unsigned);
void adc_set_resolution(unsigned,unsigned);
void adc_set_tsample_cycle(unsigned,unsigned);
void adc_set_ain_pre_scaler(unsigned);
void adc_set_mode(unsigned);
''')
    exe=stage/'adc.exe'
    run(base+['-I'+str(stage),stage/'battery.c',PORT/'tests/test_battery_telemetry.c','-o',exe]);run([exe])
    adapter=(PORT/'inktag_telink_ble.c').read_text(encoding='utf-8')
    status=stage/'status.c'
    status.write_text('''#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "battery.h"
#include "inktag_protocol_v2.h"
static battery_reading_t reading={3000,2450,89,3};
#define EPD_TEMP_UNKNOWN (-32768)
static int16_t panel=EPD_TEMP_UNKNOWN;
static int16_t epd_panel_temperature_c(void) {return panel;}
const battery_reading_t *battery_get_reading(void) {return &reading;}
static uint8_t m_display_mode=INKTAG_DISPLAY_MODE_CLOCK,epd_update_state,m_display_completion;
static int16_t m_timezone_minutes=480;
static struct {uint8_t active,transaction_id;uint32_t written;struct {uint32_t total_size;} descriptor;} m_transfer;
static uint8_t inktag_display_completion_active(const uint8_t *p) {(void)p;return 0;}
static void inktag_write_u16_le(uint8_t *p,uint16_t v) {p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static void inktag_write_u32_le(uint8_t *p,uint32_t v) {unsigned i;for(i=0;i<4;++i)p[i]=(uint8_t)(v>>(i*8));}
static void inktag_reply(uint8_t opcode,uint8_t transaction,uint8_t status,const uint8_t *payload,unsigned size)
{unsigned i;assert(opcode==4 && transaction==7 && status==0 && size==25);for(i=0;i<size;++i)printf("%02x",payload[i]);puts("");}
'''+function(adapter,'static void inktag_send_status(')+'''
int main(void) {
 inktag_send_status(4,7);
 panel=-5;reading.temperature_centi_c=-550;inktag_send_status(4,7);
 panel=0;reading.valid=0;reading.percent=255;reading.voltage_mv=0;reading.temperature_centi_c=BATTERY_TEMPERATURE_UNKNOWN;inktag_send_status(4,7);
 panel=EPD_TEMP_UNKNOWN;inktag_send_status(4,7);
 reading.valid=BATTERY_READING_VOLTAGE_VALID;reading.percent=89;reading.voltage_mv=3000;inktag_send_status(4,7);
 reading.valid=BATTERY_READING_TEMPERATURE_VALID;reading.percent=255;reading.voltage_mv=0;reading.temperature_centi_c=0;inktag_send_status(4,7);
 return 0;
}
''',encoding='utf-8')
    exe=stage/'status.exe';run(base+['-I'+str(PORT),'-I'+str(SRC),status,'-o',exe])
    lines=run([exe],capture_output=True,text=True).stdout.splitlines()
    expected=[(12,89,25,3000,392,None),(12,89,-6,3000,-88,-80),(0,255,-127,0,None,0),
              (0,255,-127,0,None,None),(4,89,-127,3000,None,None),(8,255,0,0,0,None)]
    records=[]
    assert len(lines)==len(expected)
    for line,(flags,percent,temp,mv,q4,panel_q4) in zip(lines,expected):
        p=bytes.fromhex(line);records.append(p)
        assert len(p)==25 and p[:3]==bytes([1,2,flags]) and p[6]==percent and struct.unpack_from('b',p,7)[0]==temp
        assert struct.unpack_from('<H',p,8)[0]==mv and struct.unpack_from('<h',p,14)[0]==480
        assert p[16:20]==b'ITT\x01' and p[20]==(int(q4 is not None)|2*int(panel_q4 is not None))
        assert struct.unpack_from('<hh',p,21)==(q4 or 0,panel_q4 or 0)
    assert len(records)==len(expected)
    oracle=ROOT/'.local/build-deps/inktag_temperature_sources.py'
    if oracle.exists():
        spec=importlib.util.spec_from_file_location('inktag_temp_oracle',oracle);mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
        for p,(*_,q4,panel_q4) in zip(records,expected):
            assert mod.has_temperature_source_record(p)
            assert mod.parse_temperature_sources(p)==tuple(v/16 if v is not None else None for v in (q4,panel_q4))
        print('Published InkTag CLI temperature-source decoder: all real status replies PASS')
    print('Actual GET_STATUS encoder: voltage/temperature validity, percentages, negative values, independent Q4 MCU/panel sources and unavailable readings PASS')
    att=(SRC/'app_att.c').read_text(encoding='utf-8')
    assert '0x2A6E' in att and '0x2A1F' not in att
    gatt=stage/'gatt.c'
    gatt.write_text('''#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include "battery.h"
static battery_reading_t reading={3000,2450,89,3};
static uint8_t my_tempVal[2]={0,128},my_batVal[1]={255},tempValueInCCC[2],batteryValueInCCC[2],connected;
static unsigned temp_count,battery_count;
const battery_reading_t *battery_get_reading(void) {return &reading;}
static int ble_get_connected(void) {return connected;}
static void ble_send_temp(int16_t t) {assert(t==reading.temperature_centi_c);++temp_count;}
static void ble_send_battery(uint8_t p) {assert(p==reading.percent);++battery_count;}
'''+function(att,'void ble_update_telemetry(void)')+'''
int main(void) {
 ble_update_telemetry();assert(my_tempVal[0]==0x92 && my_tempVal[1]==9 && my_batVal[0]==89);assert(!temp_count && !battery_count);
 connected=1;reading.temperature_centi_c=-550;reading.percent=60;ble_update_telemetry();assert(!temp_count && !battery_count);
 tempValueInCCC[0]=batteryValueInCCC[0]=1;reading.temperature_centi_c=0;reading.percent=50;ble_update_telemetry();assert(temp_count==1 && battery_count==1);
 ble_update_telemetry();assert(temp_count==1 && battery_count==1);
 connected=0;reading.temperature_centi_c=100;reading.percent=40;ble_update_telemetry();assert(temp_count==1 && battery_count==1 && my_batVal[0]==40);
 puts("Actual standard GATT updater: centidegree UUID/value, readable cache, subscription and connection guards, changed-only notifications PASS");return 0;
}
''',encoding='utf-8')
    exe=stage/'gatt.exe';run(base+['-I'+str(PORT),gatt,'-o',exe]);run([exe])
print('Battery/temperature host tests: PASS')
