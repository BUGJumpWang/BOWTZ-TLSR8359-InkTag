#include <stdint.h>
#include <stdio.h>
#include "epd.h"
#include "reference_ui.h"
#include "wzbz_scene_ui.h"

static void text(uint8_t plane,uint8_t target,const char *s,int16_t x,int16_t y)
{ if(plane==target&&s&&*s)ref_ui_text(s,x,y,12u,1u); }
static void header(uint8_t plane,uint8_t target,const char *title)
{ text(plane,target,"WZBZ",12,10);text(plane,target,title,74,10);if(plane==target)ref_ui_rect(10,30,380,1,1u); }
static void device_page(const wzbz_scene_ui_input_t *in)
{
 char s[48];header(in->plane,0u,"DEVICE INFO");text(in->plane,0u,"MAC",16,48);text(in->plane,0u,in->mac_address,90,48);text(in->plane,0u,"ADDRESS",16,82);text(in->plane,0u,in->device_address,90,82);
 if(in->reading&&(in->reading->valid&BATTERY_READING_VOLTAGE_VALID))sprintf(s,"%u.%02u V",(unsigned)(in->reading->voltage_mv/1000u),(unsigned)((in->reading->voltage_mv%1000u)/10u));else sprintf(s,"UNKNOWN");
 text(in->plane,0u,"BATTERY",16,116);text(in->plane,0u,s,90,116);
 if(in->reading&&(in->reading->valid&BATTERY_READING_TEMPERATURE_VALID))sprintf(s,"%d C",(int)(in->reading->temperature_centi_c/100));else sprintf(s,"UNKNOWN");text(in->plane,0u,"TEMP",16,150);text(in->plane,0u,s,90,150);
 header(in->plane,1u,"DEVICE INFO");text(in->plane,1u,"WZBZ",16,48);
}
static uint8_t timetable_bit(const wzbz_scene_ui_input_t *in,uint16_t x,uint16_t y)
{ uint32_t i=(uint32_t)(y>>3)*400u+(uint32_t)(x>>3)*8u+(x&7u);return (uint8_t)((in->timetable_get_byte(in->timetable_context,i)>>(y&7u))&1u); }
static void timetable_page(const wzbz_scene_ui_input_t *in)
{
 uint16_t x,y;if(in->timetable_get_byte)for(y=0;y<296u;y++)for(x=0;x<400u;x++){
  uint8_t ink=timetable_bit(in,x,y);uint16_t start=(uint16_t)(64u+(in->timetable_weekday-1u)*56u);uint8_t red=(uint8_t)(in->timetable_weekday>=1u&&in->timetable_weekday<=6u&&x>=start&&x<(uint16_t)(start+56u));
  if(ink&&in->plane==red)ref_ui_pixel((int16_t)x,(int16_t)y,1u);
 }header(in->plane,0u,"TIMETABLE");
}
static void countdown_page(const wzbz_scene_ui_input_t *in)
{
 char s[48];uint32_t r=in->event_time_seconds>in->now_seconds?in->event_time_seconds-in->now_seconds:0u;header(in->plane,0u,"COUNTDOWN");text(in->plane,0u,in->event_name?in->event_name:"EVENT",76,58);if(in->event_bitmap&&in->plane==0u){uint16_t x,y;for(y=0;y<16u;y++)for(x=0;x<90u;x++){uint32_t byte=(uint32_t)y*12u+(x>>3);uint8_t mask=(uint8_t)(0x80u>>(x&7u));if(in->event_bitmap[byte]&mask)ref_ui_pixel((int16_t)(16+x),(int16_t)(50+y),1u);}}
 sprintf(s,"%lu DAYS",(unsigned long)(r/86400u));text(in->plane,0u,s,16,112);sprintf(s,"%02lu:%02lu:%02lu",(unsigned long)((r/3600u)%24u),(unsigned long)((r/60u)%60u),(unsigned long)(r%60u));text(in->plane,0u,s,16,146);header(in->plane,1u,"COUNTDOWN");
}
uint8_t wzbz_scene_ui_render(const wzbz_scene_ui_input_t *in)
{ if(!in||in->plane>1u)return 0u;if(in->scene==0u)device_page(in);else if(in->scene==3u)timetable_page(in);else if(in->scene==4u)countdown_page(in);else return 0u;return 1u; }
