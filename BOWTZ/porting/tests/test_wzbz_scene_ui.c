#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "epd.h"
#include "reference_ui.h"
#include "wzbz_scene_ui.h"
uint8_t epd_buffer[EPD_PLANE_SIZE];
static uint8_t bitmap[14800];
static uint8_t byte_at(void *c,uint32_t i){(void)c;return i<sizeof(bitmap)?bitmap[i]:0;}
void ref_ui_rect(int16_t x,int16_t y,int16_t w,int16_t h,uint8_t ink){int i,j;for(j=0;j<h;j++)for(i=0;i<w;i++)ref_ui_pixel(x+i,y+j,ink);}
void ref_ui_pixel(int16_t x,int16_t y,uint8_t ink){if(x>=0&&x<400&&y>=0&&y<300){unsigned i=y*50+x/8;uint8_t b=(uint8_t)(0x80u>>(x&7));if(ink)epd_buffer[i]|=b;else epd_buffer[i]&=(uint8_t)~b;}}
int16_t ref_ui_text(const char *s,int16_t x,int16_t y,uint8_t z,uint8_t ink){while(*s){ref_ui_pixel(x,y,ink);x+=z/2+1;s++;}return x;}
int16_t ref_ui_text_width(const char *s,uint8_t z){return (int16_t)(strlen(s)*(z/2+1));}
static int px(int x,int y){return (epd_buffer[y*50+x/8]>>(7-(x&7)))&1;}
int main(void){wzbz_scene_ui_input_t in;battery_reading_t r={3720,2150,75,3};memset(&in,0,sizeof(in));in.plane=0;in.reading=&r;in.mac_address="AA:BB";in.device_address="1234";in.scene=0;assert(wzbz_scene_ui_render(&in));assert(px(12,10));assert(px(16,48));memset(epd_buffer,0,sizeof(epd_buffer));in.plane=1;assert(wzbz_scene_ui_render(&in));assert(px(12,10));assert(px(16,48));
 memset(epd_buffer,0,sizeof(epd_buffer));memset(&in,0,sizeof(in));in.scene=3;in.plane=0;in.timetable_get_byte=byte_at;in.timetable_weekday=1;bitmap[64]=2;assert(wzbz_scene_ui_render(&in));assert(!px(64,1));memset(epd_buffer,0,sizeof(epd_buffer));in.plane=1;assert(wzbz_scene_ui_render(&in));assert(px(64,1));assert(!px(63,1));
 memset(epd_buffer,0,sizeof(epd_buffer));in.scene=4;in.event_name="MEETING";in.event_time_seconds=200000;in.now_seconds=100000;assert(wzbz_scene_ui_render(&in));assert(px(12,10));memset(epd_buffer,0,sizeof(epd_buffer));in.scene=99;assert(!wzbz_scene_ui_render(&in));assert(!px(12,10));puts("wzbz_scene_ui: PASS");return 0;}
