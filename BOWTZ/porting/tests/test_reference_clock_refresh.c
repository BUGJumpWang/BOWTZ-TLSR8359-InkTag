#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "epd.h"
#include "epd_calendar.h"
#include "flash.h"
#include "reference_ui.h"

extern uint8_t epd_update_state;
uint8_t inktag_device_name_plain[18]="IKT_TL_123456";
uint8_t mac_public[6]={0x56u,0x34u,0x12u,0x38u,0xc1u,0xa4u};
static battery_reading_t reading={3000u,2450,89u,3u};
static uint8_t recovery_marker;
const battery_reading_t *battery_get_reading(void) {return &reading;}
uint8_t get_battery_level(uint16_t mv) {return (uint8_t)(mv/40u);}
uint8_t bowtz_ota_recovery_marker_load(void) {return recovery_marker;}
uint8_t bowtz_ota_recovery_marker_store(uint8_t active) {recovery_marker=active;return 1u;}
uint8_t bowtz_ota_recovery_process(void) {return 0u;}
uint8_t bowtz_ota_recovery_transfer_started(void) {return 1u;}

static uint32_t saved_voltage_at;
static uint16_t saved_voltage_mv;
static unsigned voltage_store_attempts;
static uint8_t fail_voltage_store;
uint8_t bowtz_voltage_checkpoint_load(uint32_t *t,uint16_t *mv)
{
    if (!saved_voltage_at) return 0u;
    *t=saved_voltage_at;*mv=saved_voltage_mv;return 1u;
}
uint8_t bowtz_voltage_checkpoint_store(uint32_t t,uint16_t mv)
{
    ++voltage_store_attempts;
    if (fail_voltage_store) return 0u;
    saved_voltage_at=t;saved_voltage_mv=mv;return 1u;
}

#define INKTAG_DIAG_DISABLE_BLE_RUNTIME 1
#define BOWTZ_ENABLE_WZBZ_WEBUI 0
#define wzbz_compat_active() 0u
#define EPD_BUSY 3u
#define PM_WAKEUP_PAD 1u
#define SUSPEND_DISABLE 0u
static struct {uint32_t unix_time,refresh_count;uint8_t refresh_minutes;} settings={0u,0u,1u};
static uint8_t first_draw_pending,force_refresh_flag,auto_refresh_held,sample_pending;
static uint32_t simulated_now,last_draw_unix;
static uint16_t last_reported_mv;
static enum {SIM_CLOCK,SIM_CALENDAR,SIM_INFO,SIM_STATIC} simulated_mode;
static uint32_t get_time(void) {return simulated_now;}
static void handler_time(void) {}
uint8_t battery_poll(uint32_t now) {assert(now==simulated_now);return sample_pending;}
static void ble_update_telemetry(void) {last_reported_mv=reading.voltage_mv;}
static uint8_t ble_get_connected(void) {return 0u;}
static uint8_t inktag_telink_led_output_active(void) {return 0u;}
static uint8_t inktag_telink_auto_refresh_held(void) {return auto_refresh_held;}
static uint8_t inktag_telink_static_display_active(void) {return (uint8_t)(simulated_mode==SIM_STATIC);}
static uint8_t inktag_telink_calendar_active(void) {return (uint8_t)(simulated_mode==SIM_CALENDAR);}
static uint8_t inktag_telink_device_info_active(void) {return (uint8_t)(simulated_mode==SIM_INFO);}
uint8_t inktag_telink_recovery_active(void) {return recovery_marker;}
void inktag_telink_ble_set_recovery_mode(uint8_t active) {recovery_marker=active;}
static uint8_t inktag_telink_week_start(void) {return 1u;}
static void bls_pm_setSuspendMask(unsigned mask) {(void)mask;}
static uint8_t inktag_telink_gallery_process(void) {return 0u;}
static void blt_pm_proc(void) {}
#include "app_scheduler_impl.h"
static uint8_t ram_black[15000],ram_previous[15000],physical_black[15000],physical_red[15000];
static uint8_t command,sequence,data_index,x_start,x_end,x_pos,busy_probe,accept_partial=1u;
static uint16_t y_start,y_end,y_pos;
static unsigned full_count,partial_count,init_count,clock_lut_count,clock_partial_count,clock_power_off;
static unsigned tick,hold_busy,clock_busy_until,clock_busy_ms=1500u;
static unsigned red_bytes_since_reset,black_bytes_since_reset;
static uint8_t fresh_clock_lut,mock_clock_applies_frame=1u;
static uint8_t clock_lut[227],clock_registers[256][3];

void WaitMs(unsigned ms) {tick+=ms;}
unsigned clock_time(void) {return ++tick;}
static uint8_t sensor_raw=25u,sensor_xor,sensor_busy=1u,sensor_ticks,read_bit,pulldown;
static unsigned loads,reads;
int gpio_is_output_en(unsigned pin) {assert(pin==1u);return 1;}
void gpio_set_input_en(unsigned pin,unsigned on) {assert(pin==4u);(void)on;}
void gpio_set_output_en(unsigned pin,unsigned on) {assert(pin==4u);(void)on;}
void gpio_setup_up_down_resistor(unsigned pin,unsigned mode) {assert(pin==4u);pulldown=(mode==2u);}
int gpio_read(unsigned pin)
{
    if(pin==4u) {
        assert(command==0x1bu && read_bit<8u);
        return ((sensor_raw^(pulldown?sensor_xor:0u))&(0x80u>>read_bit++))!=0;
    }
    assert(pin==3u);
    if(sensor_ticks){--sensor_ticks;return 1;}
    if(busy_probe){busy_probe=0;return 1;}
    return hold_busy!=0u || tick<clock_busy_until;
}
static void check_sensor(void)
{
    static const uint8_t raw[]={0x19,0xe7,0xfb,0xff,0,50,51,0xe6,0x7f,0x80};
    static const int16_t expected[]={25,-25,-5,-1,0,50,EPD_TEMP_UNKNOWN,EPD_TEMP_UNKNOWN,EPD_TEMP_UNKNOWN,EPD_TEMP_UNKNOWN};
    unsigned i,prior;
    for(i=0;i<sizeof(raw);i++) {
        sensor_raw=raw[i];assert(EPD_420_temperature_c()==expected[i]);assert(!pulldown);
    }
    sensor_raw=25u;sensor_xor=1u;assert(EPD_420_temperature_c()==EPD_TEMP_UNKNOWN && !pulldown);
    sensor_xor=0u;sensor_busy=0u;prior=reads;
    assert(EPD_420_temperature_c()==EPD_TEMP_UNKNOWN && reads==prior);
    sensor_busy=50u;prior=tick;
    assert(EPD_420_temperature_c()==EPD_TEMP_UNKNOWN && tick-prior==32u);
    prior=loads;assert(EPD_420_temperature_c()==EPD_TEMP_UNKNOWN && loads==prior);
    sensor_ticks=0u;sensor_busy=1u;
}
void gpio_write(unsigned pin,unsigned value) {(void)pin;(void)value;}
void EPD_init(void)
{
    ++init_count;hold_busy=0;clock_busy_until=0;clock_lut_count=0;fresh_clock_lut=0;
    red_bytes_since_reset=black_bytes_since_reset=0;
}

void EPD_WriteCmd(uint8_t cmd)
{
    unsigned i,x,y;uint8_t mask;
    command=cmd;data_index=0;
    if (cmd==0x12u) memset(clock_registers,0,sizeof(clock_registers));
    if (cmd==0x32u) {clock_lut_count=0;fresh_clock_lut=1;}
    if (cmd==0x24u) black_bytes_since_reset=0;
    if (cmd==0x26u) red_bytes_since_reset=0;
    if (cmd==0x20u && sequence==0xb1u) {
        assert(clock_registers[0x18u][0]==0x80u);
        ++loads;sensor_ticks=sensor_busy;
    }
    if (cmd==0x20u && sequence==0xf7u) {
        assert(clock_registers[0x21u][0]==0u && clock_registers[0x21u][1]==0u);
        for (i=0;i<15000u;++i) {physical_black[i]=(uint8_t)~ram_black[i];physical_red[i]=ram_previous[i];}
        hold_busy=0u;clock_busy_until=0u;
        ++full_count;
    } else if (cmd==0x20u && fresh_clock_lut) {
        static const uint8_t phase[4][7]={
            {0,0,0,0,0,0,0},{0,0xbf,0,0xff,0,0,0},
            {1,0xbf,0,0,0,2,0},{1,0x5f,0,0,0,5,0}};
        assert(sequence==0xc7u);
        assert(clock_registers[0x21u][0]==0x80u && clock_registers[0x21u][1]==0u);
        fresh_clock_lut=0;
        assert(x_start==0u && x_end==49u && y_start==0u && y_end==299u);
        assert(clock_lut_count==227u);
        assert(black_bytes_since_reset==296u*EPD_LINE_BYTES && red_bytes_since_reset==EPD_PLANE_SIZE);
        for (i=0u;i<224u;++i) assert(clock_lut[i]==(i%56u<7u?phase[i/56u][i%56u]:0u));
        assert(clock_lut[224]==4u && clock_lut[225]==0u && clock_lut[226]==0u);
        for (i=0u;i<EPD_PLANE_SIZE;++i) {
            assert(ram_previous[i]==0xffu);
            if (i<296u*EPD_LINE_BYTES && accept_partial && mock_clock_applies_frame) {
                physical_red[i]=(uint8_t)~ram_previous[i];
                physical_black[i]=(uint8_t)~ram_black[i];
            }
        }
        if (accept_partial && mock_clock_applies_frame) clock_busy_until=tick+clock_busy_ms;
        if (accept_partial && mock_clock_applies_frame) {++clock_partial_count;++partial_count;}
    } else if (cmd==0x02u && sequence==0x83u) {
        assert(red_bytes_since_reset==EPD_PLANE_SIZE);
        for(i=0;i<15000u;++i) assert(ram_previous[i]==0xffu);
        ++clock_power_off;
    } else if (cmd==0x20u && sequence==0xdcu && accept_partial) {
        for (i=0;i<15000u;++i) {
            x=i%50u;y=i/50u;
            if (x<x_start || x>x_end || y<y_start || y>y_end) assert(ram_black[i]==ram_previous[i]);
            else {
                mask=(uint8_t)(ram_black[i]^ram_previous[i]);
                physical_black[i]=(uint8_t)((physical_black[i]&~mask)|((uint8_t)~ram_black[i]&mask));
            }
        }
        ++partial_count;busy_probe=1u;
    }
}

void EPD_WriteData(uint8_t v)
{
    if (command==0x32u) {assert(clock_lut_count<sizeof(clock_lut));clock_lut[clock_lut_count++]=v;}
    if (data_index<3u) clock_registers[command][data_index]=v;
    switch (command) {
    case 0x22:sequence=v;break;
    case 0x44:if (data_index==0) x_start=v;else x_end=v;break;
    case 0x45:
        if (data_index==0) y_start=v;
        else if (data_index==1) y_start|=(uint16_t)v<<8;
        else if (data_index==2) y_end=v;
        else y_end|=(uint16_t)v<<8;
        break;
    case 0x4e:x_pos=v;break;
    case 0x4f:if (data_index==0) y_pos=v;else y_pos|=(uint16_t)v<<8;break;
    default:break;
    }
    ++data_index;
}

void EPD_SPI_Write(uint8_t v)
{
    unsigned i=(unsigned)y_pos*50u+x_pos;
    if (command==0x20u || command==0x1bu) {
        assert(sequence==0xb1u && v==0x1bu && !sensor_ticks);
        command=v;read_bit=0;reads++;return;
    }
    assert(i<15000u);
    if (command==0x24u) {ram_black[i]=v;++black_bytes_since_reset;}
    else if (command==0x26u) {ram_previous[i]=v;++red_bytes_since_reset;}
    else assert(0);
    if (++x_pos>x_end) {x_pos=x_start;if (++y_pos>y_end)y_pos=y_start;}
}

static battery_reading_t shown_voltage(uint16_t mv)
{
    battery_reading_t current={mv,BATTERY_TEMPERATURE_UNKNOWN,mv?get_battery_level(mv):BATTERY_PERCENT_UNKNOWN,
                               mv?BATTERY_READING_VOLTAGE_VALID:0u};
    return current;
}

static void check_clock(uint32_t t,uint16_t mv)
{
    unsigned i;
    battery_reading_t clock_reading=shown_voltage(mv);
    if (!sensor_xor && sensor_busy) clock_reading.valid|=REF_UI_PANEL_TEMPERATURE_VALID;
    clock_reading.temperature_centi_c=(int16_t)(sensor_raw<128?sensor_raw:sensor_raw-256)*100;
    epd_buffer_clear();ref_ui_clock_frame(0u,t,&clock_reading);ref_ui_clock_digits(t);
    for (i=0;i<15000u;++i) assert(epd_buffer[i]==physical_black[i]);
    epd_buffer_clear();ref_ui_clock_frame(1u,t,&clock_reading);
    for (i=0;i<EPD_PLANE_SIZE;++i) {
        assert(epd_buffer[i]==0u && physical_red[i]==0u);
        assert(ram_black[i]==(uint8_t)~physical_black[i]);
        /* Red RAM sentinel is temporary; compare visible red to the frame. */
    }

}

static void check_calendar(uint32_t t,uint8_t week_start,uint16_t mv)
{
    unsigned i;
    battery_reading_t display=shown_voltage(mv);
    epd_buffer_clear();ref_ui_frame(0u,t,&display);ref_ui_calendar_plane(0u,t,week_start);
    for (i=0;i<EPD_PLANE_SIZE;++i) assert(epd_buffer[i]==physical_black[i]);
    epd_buffer_clear();ref_ui_frame(1u,t,&display);ref_ui_calendar_plane(1u,t,week_start);
    for (i=0;i<EPD_PLANE_SIZE;++i) assert(epd_buffer[i]==physical_red[i]);
    for (i=0;i<EPD_PLANE_SIZE;++i) {assert(ram_black[i]==(uint8_t)~physical_black[i]);assert(ram_previous[i]==physical_red[i]);}
}

static void check_info(uint16_t mv)
{
    const uint32_t fw_version=((uint32_t)FW_VERSION_MAJOR<<16)|((uint32_t)FW_VERSION_MINOR<<8)|FW_VERSION_PATCH;
    battery_reading_t display=shown_voltage(mv);
    epd_buffer_clear();ref_ui_device_info_frame(0u,&display,mac_public,fw_version);
    assert(!memcmp(epd_buffer,physical_black,EPD_PLANE_SIZE));
    epd_buffer_clear();ref_ui_device_info_frame(1u,&display,mac_public,fw_version);
    assert(!memcmp(epd_buffer,physical_red,EPD_PLANE_SIZE));
}

static void check_ota(uint8_t percent,uint32_t received,uint32_t total,uint8_t known,uint8_t failed)
{
    unsigned i;
    battery_reading_t shown=reading;
    shown.valid=REF_UI_PANEL_TEMPERATURE_VALID|(reading.valid&BATTERY_READING_VOLTAGE_VALID);
    shown.temperature_centi_c=2500;
    epd_buffer_clear();ref_ui_ota_frame(0u,percent,received,total,known,failed,&shown);
    for (i=0;i<15000u;++i) assert(epd_buffer[i]==physical_black[i]);
    epd_buffer_clear();ref_ui_ota_frame(1u,percent,received,total,known,failed,&reading);
    for (i=0;i<EPD_PLANE_SIZE;++i) assert(epd_buffer[i]==0u);
    for (i=0;i<15000u;++i) {assert(ram_black[i]==(uint8_t)~physical_black[i]);assert(ram_previous[i]==0u);assert(!(physical_black[i]&physical_red[i]));}
}

static unsigned panel_ink(unsigned x,unsigned y)
{
    return (physical_black[y*EPD_LINE_BYTES+x/8u]>>(7u-x%8u))&1u;
}

static void ordinary_clock_update(uint32_t t,uint16_t mv)
{
    unsigned full_before=full_count,partial_before=clock_partial_count;
    epd_display(t,0,0,0);
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    assert(epd_state_handler());tick+=1600u;
#endif
    assert(!epd_state_handler());
    assert(full_count==full_before+(BOWTZ_CLOCK_PARTIAL_REFRESH?0u:1u));
    assert(clock_partial_count==partial_before+(BOWTZ_CLOCK_PARTIAL_REFRESH?1u:0u));
    check_clock(t,mv);
}

static void scheduler_step(uint32_t now,uint8_t sampled)
{
    simulated_now=now;
    sample_pending=sampled;
    main_loop();
    if (epd_state_handler()) {tick+=1600u;assert(!epd_state_handler());}
}

static void test_weekly_voltage(uint32_t start)
{
    const uint32_t week=7u*86400u;
    uint32_t changed=start+2u*week+2u;
    unsigned full,partial,stores;
    saved_voltage_at=0u;
    voltage_store_attempts=0u;
    epd_init();
    simulated_mode=SIM_INFO;
    first_draw_pending=1u;
    reading=(battery_reading_t){3001u,2450,89u,3u};
    full=full_count;
    partial=partial_count;
    scheduler_step(start,1u);
    assert(full_count==full+1u && partial_count==partial);
    assert(saved_voltage_at==start && saved_voltage_mv==3000u && voltage_store_attempts==1u);
    check_info(3000u);
    full=full_count;

    reading.voltage_mv=2890u;
    scheduler_step(start+300u,1u);
    assert(last_reported_mv==2890u);
    scheduler_step(start+week-1u,1u);
    assert(full_count==full && partial_count==partial && voltage_store_attempts==1u);
    check_info(3000u);
    reading.voltage_mv=3004u;
    scheduler_step(start+week,1u);
    assert(saved_voltage_at==start+week && saved_voltage_mv==3000u && voltage_store_attempts==2u);
    assert(full_count==full && partial_count==partial);
    check_info(3000u);

    reading.voltage_mv=2897u;
    auto_refresh_held=1u;
    scheduler_step(changed-2u,1u);
    auto_refresh_held=0u;
    reading.valid=0u;
    scheduler_step(changed-1u,1u);
    assert(full_count==full && partial_count==partial && voltage_store_attempts==2u);
    reading.valid=BATTERY_READING_VOLTAGE_VALID;
    fail_voltage_store=1u;
    scheduler_step(changed,1u);
    fail_voltage_store=0u;
    scheduler_step(changed+BATTERY_SAMPLE_INTERVAL_SECONDS-1u,0u);
    assert(full_count==full && partial_count==partial && voltage_store_attempts==3u);
    check_info(3000u);
    changed+=BATTERY_SAMPLE_INTERVAL_SECONDS;
    scheduler_step(changed,1u);
    assert(saved_voltage_at==changed && saved_voltage_mv==2900u && voltage_store_attempts==4u);
    assert(full_count==full+1u && partial_count==partial);
    scheduler_step(changed+60u,0u);
    scheduler_step(changed+300u,1u);
    assert(full_count==full+1u && partial_count==partial && voltage_store_attempts==4u);
    check_info(2900u);

    epd_init();
    first_draw_pending=1u;
    reading.voltage_mv=2820u;
    scheduler_step(changed+301u,1u);
    check_info(2900u);
    assert(voltage_store_attempts==4u);

    simulated_mode=SIM_CALENDAR;
    force_refresh_flag=1u;
    changed+=week;
    reading.voltage_mv=2846u;
    scheduler_step(changed-60u,1u);
    check_calendar(changed-60u,1u,2900u);
    full=full_count;
    scheduler_step(changed-1u,1u);
    assert(full_count==full && partial_count==partial && voltage_store_attempts==4u);
    scheduler_step(changed,1u);
    assert(full_count==full+1u && partial_count==partial && voltage_store_attempts==5u);
    check_calendar(changed,1u,2850u);
    scheduler_step(changed+300u,1u);
    assert(full_count==full+1u && partial_count==partial);

    simulated_mode=SIM_CLOCK;
    force_refresh_flag=1u;
    changed+=week;
    reading.voltage_mv=2776u;
    scheduler_step(changed-60u,1u);
    check_clock(changed-60u,2850u);
    full=full_count;
    scheduler_step(changed,1u);
    assert(full_count==full+1u && partial_count==partial && voltage_store_attempts==6u);
    check_clock(changed,2780u);
    ordinary_clock_update(changed+60u,2780u);

    simulated_mode=SIM_STATIC;
    full=full_count;
    partial=partial_count;
    stores=voltage_store_attempts;
    reading.voltage_mv=2690u;
    scheduler_step(changed+week,1u);
    assert(last_reported_mv==2690u);
    assert(full_count==full && partial_count==partial && voltage_store_attempts==stores);
}

int main(void)
{
    uint32_t t=ref_date_days(2026,9,20)*86400u+14u*3600u+42u*60u;
    unsigned i,full_before,partial_before;
    check_sensor();
    epd_init();epd_display(t,0,0,0);assert(epd_update_state);epd_state_handler();
    /* Full refresh starts BUSY; model controller completion explicitly. */
    if (!BOWTZ_CLOCK_PARTIAL_REFRESH) {hold_busy=0u;clock_busy_until=0u;epd_state_handler();}
    check_clock(t,3000u);
    assert(full_count==1u && partial_count==0u && init_count==1u);
    assert(panel_ink(314u,174u) && !panel_ink(373u,174u));
    for (i=1u;i<=9u;++i) {
        sensor_raw=(i==1u?0xfbu:i==2u?0u:25u);
        sensor_xor=i==4u?1u:0u;
        sensor_busy=i==6u?0u:1u;
        ordinary_clock_update(t+i*60u,3000u);
        assert(reading.temperature_centi_c==2450 && reading.valid==3u);
        if (i==1u) assert(!panel_ink(314u,174u) && panel_ink(373u,174u));
    }
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    assert(full_count==1u && partial_count==9u && init_count==1u);
    assert(clock_partial_count==9u && clock_power_off==9u);
#else
    assert(full_count==10u && partial_count==0u && init_count==10u);
#endif
    ordinary_clock_update(t+86399u,3000u);
    full_before=full_count;partial_before=partial_count;
    epd_display(t+86400u,0,0,0);assert(!epd_state_handler());check_clock(t+86400u,3000u);
    assert(full_count==full_before+1u && partial_count==partial_before);
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    for (i=0u;i<3u;++i) {
        uint32_t next=t+86400u+(2u*i+1u)*60u;
        unsigned finished_before=clock_power_off;
        full_before=full_count;partial_before=partial_count;
        accept_partial=1u;mock_clock_applies_frame=1u;
        tick+=60000u;
        clock_busy_ms=i==1u?5u:1500u;
        epd_display(next,0,0,0);
        assert(epd_state_handler() && full_count==full_before);
        tick+=100u;
        assert(epd_state_handler());
        tick+=210u;
        assert(!epd_state_handler());
        assert(full_count==full_before && partial_count==partial_before+1u);
        assert(clock_power_off==finished_before+1u);
        check_clock(next,3000u);
    }
#else
    full_before=full_count;
    epd_display(t+86460u,0,0,1);assert(!epd_state_handler());
    assert(full_count==full_before+1u);check_clock(t+86460u,3000u);
#endif
    epd_calendar_display(t,0,1);epd_state_handler();full_before=full_count;
    reading.voltage_mv=2780;reading.percent=76;
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    {unsigned partial_before=partial_count;epd_calendar_display(t+60u,0,1);epd_state_handler();assert(full_count==full_before && partial_count==partial_before+1u);check_calendar(t+60u,1u,3000u);}
#else
    epd_calendar_display(t+60u,0,1);epd_state_handler();assert(full_count==full_before+1u);check_calendar(t+60u,1u,3000u);
#endif
    full_before=full_count;
    epd_display(t+62u*60u,0,0,0);epd_state_handler();assert(full_count==full_before+1u);check_clock(t+62u*60u,3000u);
    t=(t/86400u+1u)*86400u;
    ordinary_clock_update(t,3000u);
    reading.temperature_centi_c=-550;reading.voltage_mv=2750;reading.percent=61;
    ordinary_clock_update(t+60u,3000u);
    reading.valid=0;reading.percent=BATTERY_PERCENT_UNKNOWN;
    ordinary_clock_update(t+120u,3000u);
    full_before=full_count;partial_before=partial_count;
    epd_ota_display(0u,0u,0u,0u);epd_state_handler();assert(full_count==full_before+1u);check_ota(0u,0u,0u,0u,0u);
    full_before=full_count;
    epd_ota_display(5120u,100000u,1u,0u);epd_state_handler();
    assert(full_count==full_before && partial_count==partial_before+1u);check_ota(5u,5120u,100000u,1u,0u);
    partial_before=partial_count;epd_ota_display(32000u,100000u,1u,1u);epd_state_handler();
    assert(partial_count==partial_before+1u);check_ota(32u,32000u,100000u,1u,1u);
    test_weekly_voltage(t+86400u+14u*3600u);
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    epd_invalidate_reference_frame();
    clock_busy_ms=5u;
    epd_ota_display_text(0u,0u,0u,"RECEIVING FIRMWARE");epd_state_handler();
    epd_ota_display_text(100000u,0u,0u,"READY TO WRITE");
    tick+=201u;assert(!epd_state_handler());
    partial_before=clock_partial_count;
    for(i=20u;i<=100u;i+=20u){
        const char *msg=i==100u?"OTA Complete. Resetting.":"VERIFYING FIRMWARE";
        battery_reading_t shown=reading;
        sensor_raw=(uint8_t)(20u+i/20u);
        shown.valid=REF_UI_PANEL_TEMPERATURE_VALID|(reading.valid&BATTERY_READING_VOLTAGE_VALID);
        shown.temperature_centi_c=(int16_t)(sensor_raw*100u);
        epd_ota_display_text(i*1000u,100000u,1u,msg);
        tick+=201u;assert(!epd_state_handler());
        epd_buffer_clear();ref_ui_ota_frame_text(0u,i,i*1000u,100000u,1u,msg,&shown);
        assert(!memcmp(epd_buffer,physical_black,EPD_PLANE_SIZE));
        assert(clock_partial_count==partial_before+i/20u);
    }
#endif
    puts("EPD B1/1B: signed sensor, invalid/out-of-range, BUSY, read mismatch, MCU isolation: PASS");
    printf("Display/SPI %s: 24-hour clock, C7 fixed settle, weekly voltage full-only-on-change, static hold and OTA: PASS\n",BOWTZ_CLOCK_PARTIAL_REFRESH?"partial":"full");
    return 0;
}
