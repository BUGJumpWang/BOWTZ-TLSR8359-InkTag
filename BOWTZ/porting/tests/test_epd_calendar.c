#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "epd.h"
#include "epd_calendar.h"
#include "reference_ui.h"

uint8_t epd_buffer[EPD_PLANE_SIZE];
uint8_t epd_update_state;
static unsigned init_count,write_count,refresh_count,frame_calls,calendar_calls;
static uint32_t wanted_time=1794475200u;
static const battery_reading_t reading={3010,2450,90,3};
const battery_reading_t *battery_get_reading(void) {return &reading;}
void epd_buffer_clear(void) {memset(epd_buffer,0,sizeof(epd_buffer));}
void epd_pixel(int16_t x,int16_t y) {(void)x;(void)y;}
void EPD_420_init(void) {++init_count;}
void EPD_420_write_plane(uint8_t cmd,const uint8_t *buffer,int size)
{
    assert(write_count<2u);assert(cmd==(write_count?0x26u:0x24u));
    assert(size==EPD_PLANE_SIZE && buffer[0]==(write_count?2u:1u));++write_count;
}
void EPD_420_refresh_start(void) {++refresh_count;}
void ref_ui_frame(uint8_t plane,uint32_t time,const battery_reading_t *value)
{assert(time==wanted_time && value->voltage_mv==3010u && value->temperature_centi_c==2450);assert(plane==frame_calls);++frame_calls;}
void ref_ui_calendar_plane(uint8_t plane,uint32_t time,uint8_t week)
{assert(time==wanted_time && week==1u);assert(plane==calendar_calls);++calendar_calls;epd_buffer[0]=(uint8_t)(plane+1u);}
int main(void)
{
    epd_calendar_display(wanted_time,1u,1u);
    assert(init_count==1u && write_count==2u && refresh_count==1u && epd_update_state==1u);
    assert(frame_calls==2u && calendar_calls==2u);
    epd_calendar_display(wanted_time,0u,0u);assert(init_count==1u);
    puts("BOWTZ Chinese calendar dispatcher: planes, week start, async refresh, busy guard: PASS");return 0;
}
