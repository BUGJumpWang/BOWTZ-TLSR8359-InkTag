#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "drivers.h"
#include "battery.h"

uint8_t mock_gpio_func=0xa5,mock_gpio_out=0x5a,mock_gpio_oen=0xf0;
static uint8_t analog_regs[256],prescaler,powered,clocked,fifo;
static uint32_t ticks;
static volatile uint32_t *buffer;
static unsigned conversions,init_count;
static int missing,negative;
static uint16_t voltage_code=2614,temperature_code=1137;

uint32_t clock_time(void) {return ++ticks;}
int clock_time_exceed(uint32_t start,unsigned us) {return ++ticks-start>us;}
void WaitUs(unsigned us) {ticks+=us;}
uint8_t analog_read(unsigned reg) {return analog_regs[reg];}
void analog_write(unsigned reg,unsigned value) {analog_regs[reg]=(uint8_t)value;}
void gpio_set_input_en(unsigned pin,unsigned enabled)
{assert(pin==GPIO_PB7);if(enabled) analog_regs[areg_gpio_pb_ie]|=0x80;else analog_regs[areg_gpio_pb_ie]&=0x7f;}
void adc_init(void) {++init_count;powered=0;clocked=1;fifo=0;}
void adc_vbat_init(unsigned pin)
{assert(pin==GPIO_PB7);prescaler=ADC_PRESCALER_1F8;mock_gpio_func|=0x80;mock_gpio_out|=0x80;mock_gpio_oen&=0x7f;gpio_set_input_en(pin,0);}
void adc_reset_adc_module(void) {}
void adc_power_on_sar_adc(unsigned on) {powered=(uint8_t)on;}
void adc_enable_clk_24m_to_sar_adc(unsigned on) {clocked=(uint8_t)on;}
void adc_config_misc_channel_buf(uint16_t *p,unsigned size) {assert(size==32u && ((uintptr_t)p&15u)==0);buffer=(volatile uint32_t *)p;}
void dfifo_enable_dfifo2(void)
{
    static const int noise[8]={-20,20,-1,1,0,0,-2,2};unsigned i;
    uint16_t code=prescaler==ADC_PRESCALER_1F8?voltage_code:temperature_code;
    assert(powered && clocked);++conversions;fifo=1;
    if(prescaler==ADC_PRESCALER_1) assert(!(analog_regs[7]&16u));
    for(i=0;i<8u;++i) buffer[i]=missing?0u:negative?0x2001u:(uint16_t)(code+noise[i]);
}
void dfifo_disable_dfifo2(void) {fifo=0;}
void adc_set_chn_enable_and_max_state_cnt(unsigned c,unsigned n) {assert(c==ADC_MISC_CHN && n==2u);}
void adc_set_state_length(unsigned a,unsigned b,unsigned c) {assert(a==240u && b==0u && c==10u);}
void adc_set_vref_vbat_divider(unsigned v) {assert(v==ADC_VBAT_DIVIDER_OFF);}
void adc_set_ain_channel_differential_mode(unsigned ch,unsigned p,unsigned n) {assert(ch==ADC_MISC_CHN && p==TEMSENSORP && n==TEMSENSORN);}
void adc_set_ref_voltage(unsigned ch,unsigned v) {assert(ch==ADC_MISC_CHN && v==ADC_VREF_1P2V);}
void adc_set_resolution(unsigned ch,unsigned v) {assert(ch==ADC_MISC_CHN && v==RES14);}
void adc_set_tsample_cycle(unsigned ch,unsigned v) {assert(ch==ADC_MISC_CHN && v==SAMPLING_CYCLES_6);}
void adc_set_ain_pre_scaler(unsigned v) {assert(v==ADC_PRESCALER_1);prescaler=(uint8_t)v;}
void adc_set_mode(unsigned v) {assert(v==ADC_NORMAL_MODE);}

static void check_off(void)
{assert(!powered && !clocked && !fifo && (analog_regs[7]&16u));assert(mock_gpio_func==0xa5 && mock_gpio_out==0x5a && mock_gpio_oen==0xf0 && analog_regs[areg_gpio_pb_ie]==0xd5);}

int main(void)
{
    const battery_reading_t *r;unsigned i,before;int16_t t;
    analog_regs[areg_gpio_pb_ie]=0xd5;
    assert(get_battery_level(0)==0 && get_battery_level(2199)==0 && get_battery_level(2200)==0);
    assert(get_battery_level(2650)==50 && get_battery_level(3100)==100 && get_battery_level(65535)==100);
    for(i=2201;i<=3600;++i) assert(get_battery_level((uint16_t)i)>=get_battery_level((uint16_t)(i-1)));
    assert(battery_voltage_from_adc(2614,1175)==2999u);
    assert(battery_voltage_from_adc(0,1175)==0 && battery_voltage_from_adc(8191,1175)==0 && battery_voltage_from_adc(2614,999)==0);
    for(i=0;i<=1000;++i) {
        int32_t expected=-3900+(int32_t)i*12;
        uint32_t uv=(uint32_t)(130000+((expected+4000)*510+50)/100);
        uint16_t code=(uint16_t)((uv*8192u+587500u)/1175000u);
        t=battery_temperature_from_adc(code,1175);
        assert(t!=BATTERY_TEMPERATURE_UNKNOWN && t-expected<16 && expected-t<16);
    }
    assert(battery_temperature_from_adc(0,1175)==BATTERY_TEMPERATURE_UNKNOWN);
    assert(battery_temperature_from_adc(0x2001,1175)==BATTERY_TEMPERATURE_UNKNOWN);
    assert(battery_temperature_from_adc(5000,1175)==BATTERY_TEMPERATURE_UNKNOWN);
    battery_init();r=battery_get_reading();assert(!r->valid && r->percent==255 && get_temperature_c()==BATTERY_TEMPERATURE_UNKNOWN);
    assert(battery_poll(1000));assert(conversions==2 && init_count==2);check_off();
    assert(r->valid==3u && r->voltage_mv==2999u && r->percent==89u && get_temperature_c()==25);
    assert(r->temperature_centi_c>=2450 && r->temperature_centi_c<=2510);
    before=conversions;assert(!battery_poll(1001) && !battery_poll(1299) && conversions==before);
    temperature_code=1030;assert(battery_poll(1300));check_off();assert(r->temperature_centi_c<0 && get_temperature_c()<0);
    missing=1;before=ticks;assert(battery_poll(1600));assert(ticks-before<2000);check_off();
    assert(r->valid==0 && r->voltage_mv==0 && r->percent==255 && get_temperature_c()==BATTERY_TEMPERATURE_UNKNOWN);
    before=conversions;assert(!battery_poll(1629) && before==conversions);
    missing=0;negative=1;assert(battery_poll(1630));assert(!r->valid);check_off();
    negative=0;temperature_code=1137;assert(battery_poll(1660));assert(r->valid==3);check_off();
    assert(battery_poll(10));assert(r->valid==3);check_off(); /* clock correction */
    puts("ADC telemetry: supply conversion, 1001 temperature points, negative Celsius, capacity bounds, trimmed noise, cache/retry, time correction, timeout, invalid rejection, GPIO restoration, ADC/sensor shutdown: PASS");
    return 0;
}
