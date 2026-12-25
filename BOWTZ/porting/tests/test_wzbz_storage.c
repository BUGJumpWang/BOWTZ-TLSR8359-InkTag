#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../wzbz_storage.h"
#include "storage_stubs/storage_stub.h"
int main(void){uint8_t enc[300],out[64];uint32_t i,c=0xfffffffful;uint16_t n=0;wzbz_settings_t s,t;for(i=0;i<14800;){uint32_t r=14800-i;if(r>128)r=128;enc[n++]=(uint8_t)(0x80u|(r-3u));enc[n++]=0x55;i+=r;}for(i=0;i<14800;i++){uint8_t k;c^=0x55;for(k=0;k<8;k++)c=(c>>1)^((c&1)?0xedb88320ul:0);}c^=0xfffffffful;storage_stub_reset();assert(wzbz_storage_begin(n+32u,c));assert(wzbz_storage_write(0,enc,n));assert(wzbz_storage_finish()&&wzbz_storage_valid());assert(wzbz_storage_read(500,out,sizeof(out)));for(i=0;i<sizeof(out);i++)assert(out[i]==0x55);memset(&s,0,sizeof(s));s.week_start=1;s.temperature_offset=-2;s.events[0].month=12;s.events[0].day=31;s.events[0].calendar=1;s.events[0].kind=1;s.countdown_slots[0]=0;s.power_settings[0]=100;s.label_bitmaps[9][191]=0xa5;assert(wzbz_settings_save(&s));assert(wzbz_settings_load(&t));assert(!memcmp(&s,&t,sizeof(s)));puts("WZBZ storage focused test: PASS");return 0;}
