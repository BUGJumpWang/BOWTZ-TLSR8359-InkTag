#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "epd.h"
#include "epd_calendar.h"
#include "reference_ui.h"

extern uint8_t epd_update_state;
uint8_t inktag_device_name_plain[14]="IKT_TL_123456";
static battery_reading_t reading={3000,2450,89,3};
const battery_reading_t *battery_get_reading(void) {return &reading;}
static uint8_t ram_black[15000],ram_previous[15000],physical_black[15000],physical_red[15000];
static uint8_t command,sequence,data_index,x_start,x_end,x_pos,busy_probe,accept_partial=1u;
static uint16_t y_start,y_end,y_pos;
static unsigned full_count,partial_count,init_count;

void WaitMs(unsigned ms) {(void)ms;}
unsigned clock_time(void) {static unsigned t;return ++t;}
int gpio_read(unsigned pin) {(void)pin;if(busy_probe){busy_probe=0;return 1;}return 0;}
void gpio_write(unsigned pin,unsigned value) {(void)pin;(void)value;}
void EPD_init(void) {++init_count;}

void EPD_WriteCmd(uint8_t cmd)
{
    unsigned i,x,y;uint8_t mask;
    command=cmd;data_index=0;
    if (cmd==0x20u && sequence==0xf7u) {
        for (i=0;i<15000u;++i) {physical_black[i]=(uint8_t)~ram_black[i];physical_red[i]=ram_previous[i];}
        ++full_count;
    } else if (cmd==0x20u && sequence==0xdcu && accept_partial) {
        for (i=0;i<15000u;++i) {
            x=i%50u;y=i/50u;
            if (x<x_start || x>x_end || y<y_start || y>y_end) assert(ram_black[i]==(uint8_t)~ram_previous[i]);
            else {
                mask=(uint8_t)(ram_black[i]^(uint8_t)~ram_previous[i]);
                physical_black[i]=(uint8_t)((physical_black[i]&~mask)|((uint8_t)~ram_black[i]&mask));
            }
        }
        ++partial_count;busy_probe=1u;
    }
}

void EPD_WriteData(uint8_t v)
{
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
    assert(i<15000u);
    if (command==0x24u) ram_black[i]=v;
    else if (command==0x26u) ram_previous[i]=v;
    else assert(0);
    if (++x_pos>x_end) {x_pos=x_start;if (++y_pos>y_end)y_pos=y_start;}
}

static void check_clock(uint32_t t)
{
    unsigned i;
    epd_buffer_clear();ref_ui_frame(0,t,&reading);ref_ui_clock_digits(t);
    for (i=0;i<15000u;++i) assert(epd_buffer[i]==physical_black[i]);
    epd_buffer_clear();ref_ui_frame(1,t,&reading);
    for (i=0;i<15000u;++i) assert(epd_buffer[i]==physical_red[i]);
    /* Explicit refresh after a partial must have normal colour RAM again. */
    for (i=0;i<15000u;++i) {assert(ram_black[i]==(uint8_t)~physical_black[i]);assert(ram_previous[i]==physical_red[i]);}
}

int main(void)
{
    uint32_t t=ref_date_days(2026,9,20)*86400u+14u*3600u+28u*60u;
    unsigned i,full_before;
    epd_init();epd_display(t,0,0,0);assert(epd_update_state);epd_state_handler();check_clock(t);
    assert(full_count==1u && partial_count==0u && init_count==1u);
    for (i=1u;i<=59u;++i) {epd_display(t+i*60u,0,0,0);epd_state_handler();check_clock(t+i*60u);}
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    assert(full_count==1u && partial_count==59u && init_count==1u);
#else
    assert(full_count==60u && partial_count==0u && init_count==60u);
#endif
    epd_display(t+60u*60u,0,0,0);epd_state_handler();check_clock(t+60u*60u);
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    assert(init_count==2u);
#endif
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    /* Simulate a controller that ignores 0xDC: missing BUSY must recover via
     * a full waveform so a scheduled minute never remains visually stale. */
    full_before=full_count;accept_partial=0u;
    epd_display(t+61u*60u,0,0,0);epd_state_handler();
    assert(full_count==full_before+1u && init_count==3u && partial_count==59u);
    check_clock(t+61u*60u);accept_partial=1u;
#else
    full_before=full_count;
    epd_display(t+61u*60u,0,0,1);epd_state_handler();assert(full_count==full_before+1u);check_clock(t+61u*60u);
#endif
    epd_calendar_display(t,0,1);epd_state_handler();full_before=full_count;
    epd_display(t+62u*60u,0,0,0);epd_state_handler();assert(full_count==full_before+1u);check_clock(t+62u*60u);
    full_before=full_count;
    t=(t/86400u+1u)*86400u;epd_display(t,0,0,0);epd_state_handler();assert(full_count==full_before+1u);check_clock(t);
    full_before=full_count;
    reading.temperature_centi_c=-550;reading.voltage_mv=2750;reading.percent=61;
    epd_display(t+60u,0,0,0);epd_state_handler();assert(full_count==full_before+1u);check_clock(t+60u);
    full_before=full_count;reading.valid=0;reading.percent=BATTERY_PERCENT_UNKNOWN;
    epd_display(t+120u,0,0,0);epd_state_handler();assert(full_count==full_before+1u);check_clock(t+120u);
    printf("Clock/SPI %s: rendered physical pixel changes, old-frame polarity, unchanged red, controller-init cadence, RAM restoration, page changes, midnight: PASS\n",BOWTZ_CLOCK_PARTIAL_REFRESH?"partial":"full");
    return 0;
}
