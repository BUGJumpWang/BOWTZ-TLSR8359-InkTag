#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "epd.h"
#include "reference_ui.h"
#include "reference_calendar.h"

uint8_t epd_buffer[EPD_PLANE_SIZE];
uint8_t inktag_device_name_plain[14]="IKT_TL_123456";
static uint8_t black[EPD_PLANE_SIZE],red[EPD_PLANE_SIZE];

static void dump(const char *prefix,const char *suffix,const uint8_t *data)
{
    char name[512];FILE *f;
    assert(strlen(prefix)<480u);sprintf(name,"%s_%s.bin",prefix,suffix);
    f=fopen(name,"wb");assert(f);assert(fwrite(data,1,EPD_PLANE_SIZE,f)==EPD_PLANE_SIZE);fclose(f);
}

int main(int argc,char **argv)
{
    ref_date_t d;uint32_t days,t;uint16_t remaining;const char *term;char text[32];
    unsigned y,m,day;uint16_t i;uint8_t plane,clock;
    battery_reading_t reading={3000,2450,89,3};
    ref_ui_telemetry_text(&reading,text);assert(strcmp(text,"24.5℃ 3.00V")==0);
    reading.temperature_centi_c=-550;ref_ui_telemetry_text(&reading,text);assert(strcmp(text,"-5.5℃ 3.00V")==0);
    assert(ref_ui_text_width(text,12u)<400);
    reading.temperature_centi_c=0;ref_ui_telemetry_text(&reading,text);assert(strcmp(text,"0.0℃ 3.00V")==0);
    ref_ui_telemetry_text(0,text);assert(strcmp(text,"--℃ --V")==0);
    assert(ref_ui_text_width("INKTAG",16u)>ref_ui_text_width("INKTAG",12u));
    assert(ref_ui_text_width("[IKT-TL-123456]",12u)<110);
    memset(epd_buffer,0,sizeof(epd_buffer));
    ref_ui_logo(1u,346,283,12u);
    assert(epd_buffer[283u*EPD_LINE_BYTES+346u/8u]&(uint8_t)(0x80u>>(346u&7u)));
    assert(epd_buffer[295u*EPD_LINE_BYTES+346u/8u]&(uint8_t)(0x80u>>(346u&7u)));
    assert(epd_buffer[284u*EPD_LINE_BYTES+346u/8u]&(uint8_t)(0x80u>>(346u&7u)));
    assert(!(epd_buffer[284u*EPD_LINE_BYTES+350u/8u]&(uint8_t)(0x80u>>(350u&7u))));
    assert(epd_buffer[288u*EPD_LINE_BYTES+346u/8u]&(uint8_t)(0x80u>>(346u&7u)));
    memset(epd_buffer,0,sizeof(epd_buffer));
    ref_ui_frame(0u,ref_date_days(2026,9,20)*86400u,&reading);
    assert(epd_buffer[283u*EPD_LINE_BYTES+11u/8u]&(uint8_t)(0x80u>>(11u&7u)));
    assert(epd_buffer[283u*EPD_LINE_BYTES+16u/8u]&(uint8_t)(0x80u>>(16u&7u)));
    assert(epd_buffer[289u*EPD_LINE_BYTES+34u/8u]&(uint8_t)(0x80u>>(34u&7u)));
    reading.temperature_centi_c=2450;
    if (argc>=9) {reading.temperature_centi_c=(int16_t)atoi(argv[7]);reading.voltage_mv=(uint16_t)atoi(argv[8]);}
    if (argc==2 && strcmp(argv[1],"--dates")==0) {
        while (scanf("%u %u %u",&y,&m,&day)==3) {
            days=ref_date_days((uint16_t)y,(uint8_t)m,(uint8_t)day);
            ref_date_from_days(days,&d);
            printf("%u %u %u %u %u %u %u %u %u %u\n",(unsigned)days,d.year,d.month,d.day,d.weekday,d.iso_week,d.lunar_year,d.lunar_month,d.lunar_day,d.lunar_leap);
        }
        return 0;
    }
    days=ref_date_days(2026,9,20);ref_date_from_days(days,&d);
    assert(d.year==2026 && d.month==9 && d.day==20 && d.weekday==0 && d.iso_week==38);
    assert(d.lunar_valid && d.lunar_year==2026 && d.lunar_month==8 && d.lunar_day==10 && !d.lunar_leap);
    assert(ref_day_policy(&d)==2u);
    term=ref_next_term(days,&remaining);assert(term && strcmp(term,"秋分")==0 && remaining==3u);
    ref_lunar_text(&d,text);assert(strcmp(text,"八月初十")==0);
    ref_lunar_year_text(&d,text);assert(strcmp(text,"丙午马年")==0);
    ref_date_from_days(ref_date_days(2026,9,25),&d);
    assert(ref_day_policy(&d)==1u);{uint8_t accent=0;assert(strcmp(ref_day_label(ref_date_days(2026,9,25),&d,&accent),"中秋节")==0 && accent);}
    for (clock=0u;clock<2u;++clock) {
        t=days*86400u+14u*3600u+28u*60u;
        if (argc>=6) t=ref_date_days((uint16_t)atoi(argv[2]),(uint8_t)atoi(argv[3]),(uint8_t)atoi(argv[4]))*86400u+(uint32_t)atoi(argv[5])*60u;
        for (plane=0u;plane<2u;++plane) {
            memset(epd_buffer,0,sizeof(epd_buffer));
            if (clock) {ref_ui_clock_frame(plane,t,&reading);if (!plane) ref_ui_clock_digits(t);}
            else {ref_ui_frame(plane,t,&reading);ref_ui_calendar_plane(plane,t,argc>=7?(uint8_t)atoi(argv[6]):1u);}
            memcpy(plane?red:black,epd_buffer,EPD_PLANE_SIZE);
        }
        for (i=0u;i<EPD_PLANE_SIZE;++i) {
            if (black[i]&red[i]) {fprintf(stderr,"overlap byte %u: %02x %02x\n",i,black[i],red[i]);return 2;}
            if (clock && red[i]) {fprintf(stderr,"clock page red byte %u: %02x\n",i,red[i]);return 3;}
        }
        if (argc>=2) {
            char prefix[512];sprintf(prefix,"%s_%s",argv[1],clock?"clock":"calendar");
            dump(prefix,"black",black);dump(prefix,"red",red);
        }
    }
    memset(epd_buffer,0,sizeof(epd_buffer));ref_ui_clock_digits(3600u);
    assert(epd_buffer[103u*EPD_LINE_BYTES+(134u>>3)] & (uint8_t)(0x80u>>(134u&7u)));
    assert(!(epd_buffer[143u*EPD_LINE_BYTES+(140u>>3)] & (uint8_t)(0x80u>>(140u&7u))));
    assert(epd_buffer[178u*EPD_LINE_BYTES+(143u>>3)] & (uint8_t)(0x80u>>(143u&7u)));
    assert(epd_buffer[110u*EPD_LINE_BYTES+(193u>>3)] & (uint8_t)(0x80u>>(193u&7u)));
    assert(epd_buffer[175u*EPD_LINE_BYTES+(205u>>3)] & (uint8_t)(0x80u>>(205u&7u)));
    assert(!(epd_buffer[144u*EPD_LINE_BYTES+(200u>>3)] & (uint8_t)(0x80u>>(200u&7u))));
    assert(!(epd_buffer[143u*EPD_LINE_BYTES+(50u>>3)] & (uint8_t)(0x80u>>(50u&7u))));
    memset(epd_buffer,0,sizeof(epd_buffer));ref_ui_clock_digits(14u*3600u+28u*60u);
    assert(epd_buffer[85u*EPD_LINE_BYTES+(106u>>3)] & (uint8_t)(0x80u>>(106u&7u)));
    memset(epd_buffer,0,sizeof(epd_buffer));ref_ui_clock_digits(days*86400u);
    for (i=0u;i<EPD_PLANE_SIZE;++i) if (epd_buffer[i]) {
        unsigned x=(i%EPD_LINE_BYTES)*8u,ypos=i/EPD_LINE_BYTES;
        assert(x>=REF_CLOCK_X && x<REF_CLOCK_X+REF_CLOCK_W && ypos>=REF_CLOCK_Y && ypos<REF_CLOCK_Y+REF_CLOCK_H);
    }
    memset(epd_buffer,0,sizeof(epd_buffer));ref_ui_ota_frame(0u,37u,35400u,95888u,1u,0u,&reading);memcpy(black,epd_buffer,EPD_PLANE_SIZE);
    memset(epd_buffer,0,sizeof(epd_buffer));ref_ui_ota_frame(1u,37u,35400u,95888u,1u,0u,&reading);memcpy(red,epd_buffer,EPD_PLANE_SIZE);
    for (i=0u;i<EPD_PLANE_SIZE;++i) assert(!(black[i]&red[i]));
    if (argc>=2) {char prefix[512];sprintf(prefix,"%s_ota",argv[1]);dump(prefix,"black",black);dump(prefix,"red",red);}
    puts("Reference Chinese UI: dates, lunar text, holidays, square logo, clear footer identity, telemetry and partial cadence: PASS");
    return 0;
}
