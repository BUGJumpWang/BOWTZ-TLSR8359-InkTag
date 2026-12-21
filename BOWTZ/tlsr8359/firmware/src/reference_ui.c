#include <stdint.h>
#include <stdio.h>
#include "tl_common.h"
#include "epd.h"
#include "reference_ui.h"
#include "reference_ui_font.h"

extern uint8_t inktag_device_name_plain[14];

void ref_ui_pixel(int16_t x,int16_t y,uint8_t ink)
{
    uint16_t i; uint8_t bit;
    if (x<0 || y<0 || x>=EPD_WIDTH || y>=EPD_HEIGHT) return;
    i=(uint16_t)(y*EPD_LINE_BYTES+(x>>3)); bit=(uint8_t)(0x80u>>(x&7));
    if (ink) epd_buffer[i]|=bit; else epd_buffer[i]&=(uint8_t)~bit;
}

void ref_ui_rect(int16_t x,int16_t y,int16_t w,int16_t h,uint8_t ink)
{
    int16_t dx,dy;
    for (dy=0;dy<h;++dy) for (dx=0;dx<w;++dx) ref_ui_pixel(x+dx,y+dy,ink);
}

void ref_ui_round_rect(int16_t x,int16_t y,int16_t w,int16_t h,uint8_t r,uint8_t ink)
{
    int16_t dx,dy,cx,cy;
    for (dy=0;dy<h;++dy) for (dx=0;dx<w;++dx) {
        cx=dx<r?r-dx:dx>=w-r?dx-(w-r-1):0;
        cy=dy<r?r-dy:dy>=h-r?dy-(h-r-1):0;
        if (cx*cx+cy*cy<=r*r) ref_ui_pixel(x+dx,y+dy,ink);
    }
}

static uint16_t next_code(const char **text)
{
    const uint8_t *p=(const uint8_t *)*text; uint16_t c=*p++;
    if ((c&0xe0u)==0xc0u && *p) {c=(uint16_t)(((c&31u)<<6)|(*p++&63u));}
    else if ((c&0xf0u)==0xe0u && p[0] && p[1]) {
        c=(uint16_t)(((c&15u)<<12)|((p[0]&63u)<<6)|(p[1]&63u));p+=2;
    }
    *text=(const char *)p;return c;
}

static const ref_glyph_t *glyph(uint16_t code,uint8_t size)
{
    const ref_glyph_t *table=size==16u?ref_glyph_16:ref_glyph_12;
    int16_t left=0,right=(int16_t)REF_GLYPH_COUNT-1,mid;
    while (left<=right) {
        mid=(int16_t)((left+right)/2);
        if (table[mid].code==code) return table+mid;
        if (table[mid].code<code) left=mid+1;else right=mid-1;
    }
    return 0;
}

int16_t ref_ui_text_width(const char *text,uint8_t size)
{
    int16_t width=0; const ref_glyph_t *g;
    while (*text) {g=glyph(next_code(&text),size);width+=(g?g->width:size)+1;}
    return width?width-1:0;
}

int16_t ref_ui_text(const char *text,int16_t x,int16_t y,uint8_t size,uint8_t ink)
{
    uint8_t row,col,stride; const ref_glyph_t *g; const uint8_t *bits=size==16u?ref_bitmap_16:ref_bitmap_12;
    while (*text) {
        g=glyph(next_code(&text),size);
        if (!g) {x+=size+1;continue;}
        stride=(uint8_t)((g->width+7u)/8u);
        for (row=0;row<size;++row) for (col=0;col<g->width;++col)
            if (bits[g->offset+row*stride+(col>>3)]&(0x80u>>(col&7u))) {
                ref_ui_pixel(x+col,y+row,ink);
                ref_ui_pixel(x+col+1,y+row,ink);
            }
        x+=g->width+1;
    }
    return x;
}

static void colored_text(uint8_t plane,uint8_t red,const char *text,int16_t x,int16_t y,uint8_t size)
{
    if (plane==red) ref_ui_text(text,x,y,size,1u);
}

static void battery(uint8_t plane,const battery_reading_t *reading)
{
    int16_t fill;
    if (plane) return;
    ref_ui_rect(363,8,24,1,1);ref_ui_rect(363,16,24,1,1);
    ref_ui_rect(363,8,1,9,1);ref_ui_rect(386,8,1,9,1);ref_ui_rect(387,11,2,3,1);
    if (reading && (reading->valid & BATTERY_READING_VOLTAGE_VALID)) {
        fill=(int16_t)(reading->percent*20u/100u);
        ref_ui_rect(365,10,fill,5,1);
    } else ref_ui_text("?",372,8,12,1);
}

void ref_ui_telemetry_text(const battery_reading_t *reading,char *text)
{
    char temp[16],voltage[16];int16_t tenths;
    if (reading && (reading->valid & BATTERY_READING_TEMPERATURE_VALID)) {
        tenths=(int16_t)((reading->temperature_centi_c>=0?reading->temperature_centi_c+5:reading->temperature_centi_c-5)/10);
        sprintf(temp,"%s%u.%u℃",tenths<0?"-":"",(unsigned)((tenths<0?-tenths:tenths)/10),(unsigned)((tenths<0?-tenths:tenths)%10));
    } else sprintf(temp,"--℃");
    if (reading && (reading->valid & BATTERY_READING_VOLTAGE_VALID))
        sprintf(voltage,"%u.%02uV",(unsigned)(reading->voltage_mv/1000u),(unsigned)((reading->voltage_mv%1000u)/10u));
    else sprintf(voltage,"--V");
    sprintf(text,"%s %s",temp,voltage);
}

void ref_ui_frame(uint8_t plane,uint32_t unix_time,const battery_reading_t *reading)
{
    ref_date_t date; uint32_t days=unix_time/86400u;
    char s[40]; const char *term; uint16_t remaining; int16_t x,width;
    static const char *const weekdays[7]={"日","一","二","三","四","五","六"};
    ref_date_from_days(days,&date);
    if (!plane) {
        ref_ui_rect(0,0,400,1,1);ref_ui_rect(0,299,400,1,1);
        ref_ui_rect(0,0,1,300,1);ref_ui_rect(399,0,1,300,1);
        ref_ui_rect(10,44,380,1,1);ref_ui_rect(10,279,380,1,1);
    }
    sprintf(s,"%04u",(unsigned)date.year);colored_text(plane,1,s,9,4,16);
    colored_text(plane,0,"年",52,7,12);
    sprintf(s,"%u",(unsigned)date.month);colored_text(plane,1,s,date.month>=10u?64:67,4,16);
    colored_text(plane,0,"月",82,7,12);
    sprintf(s,"%02u",(unsigned)date.day);colored_text(plane,1,s,95,4,16);
    colored_text(plane,0,"日",119,7,12);
    colored_text(plane,0,"[",141,7,12);
    sprintf(s,"%02u",(unsigned)date.iso_week);colored_text(plane,1,s,148,8,12);
    colored_text(plane,0,"周]",163,7,12);
    colored_text(plane,0,"星期",9,27,12);
    colored_text(plane,(uint8_t)(date.weekday==0u),weekdays[date.weekday],35,27,12);
    ref_lunar_year_text(&date,s);
    if (date.lunar_valid) {
        char piece[7]; uint8_t i;
        for (i=0;i<4u;++i) {piece[0]=s[i*3];piece[1]=s[i*3+1];piece[2]=s[i*3+2];piece[3]=0;colored_text(plane,(uint8_t)(i==2u),piece,57+i*13,27,12);}
    }
    ref_lunar_text(&date,s);colored_text(plane,1,s,117,27,12);
    ref_ui_telemetry_text(reading,s);
    x=(int16_t)(359-ref_ui_text_width(s,12));colored_text(plane,0,s,x,9,12);
    battery(plane,reading);
    term=ref_next_term(days,&remaining);
    if (term) {
        sprintf(s,"%u天",(unsigned)remaining);
        width=ref_ui_text_width("距",12)+ref_ui_text_width(term,16)+ref_ui_text_width(s,12)+6;
        x=(int16_t)(389-width);colored_text(plane,0,"距",x,30,12);x+=15;
        colored_text(plane,1,term,x,25,16);x+=ref_ui_text_width(term,16)+3;
        colored_text(plane,0,s,x,30,12);
    }
    sprintf(s,"[%s]",(const char *)inktag_device_name_plain);colored_text(plane,0,s,10,284,12);
    if (plane) {
        ref_ui_round_rect(346,284,45,12,3,1);
        ref_ui_round_rect(347,285,43,10,2,0);
        ref_ui_text("INKTAG",348,284,12,1);
    }
}

static void digit(uint8_t n,int16_t x,int16_t y)
{
    static const uint8_t masks[10]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    uint8_t m;
    /* Modern capsule digits: every stroke has the same width and radius;
     * adjoining strokes overlap to create smooth, filled joins. */
    if(n==1u) {ref_ui_round_rect((int16_t)(x+21),(int16_t)(y+5),12,112,6,1);return;}
    m=masks[n];
    if (m&1u) ref_ui_round_rect((int16_t)(x+3),y,49,12,6,1);
    if (m&8u) ref_ui_round_rect((int16_t)(x+3),(int16_t)(y+110),49,12,6,1);
    if (m&64u) ref_ui_round_rect((int16_t)(x+3),(int16_t)(y+55),49,12,6,1);
    if (m&32u) ref_ui_round_rect(x,(int16_t)(y+6),12,(m&64u)?61:49,6,1);
    if (m&2u) ref_ui_round_rect((int16_t)(x+43),(int16_t)(y+6),12,(m&64u)?61:49,6,1);
    if (m&16u) ref_ui_round_rect(x,(int16_t)(y+((m&64u)?55:67)),12,(m&64u)?61:49,6,1);
    if (m&4u) ref_ui_round_rect((int16_t)(x+43),(int16_t)(y+((m&64u)?55:67)),12,(m&64u)?61:49,6,1);
}

void ref_ui_clock_digits(uint32_t unix_time)
{
    uint32_t sod=unix_time%86400u;uint8_t hh=(uint8_t)(sod/3600u),mm=(uint8_t)((sod/60u)%60u);
    digit(hh/10u,56,100);digit(hh%10u,124,100);
    ref_ui_rect(194,128,12,12,1);ref_ui_rect(194,184,12,12,1);
    digit(mm/10u,222,100);digit(mm%10u,290,100);
}

void ref_ui_calendar_plane(uint8_t plane,uint32_t unix_time,uint8_t week_start)
{
    static const char *const weeknames[7]={"日","一","二","三","四","五","六"};
    ref_date_t today,date; uint32_t days=unix_time/86400u,first;
    uint8_t offset,count,rows,col,row,n,wd,red,accent,policy,selected;
    int16_t left,right,top,bottom,x,y;char s[24];const char *label;
    ref_date_from_days(days,&today);
    first=days-today.day+1u;count=ref_month_days(today.year,today.month);
    if (week_start>6u) week_start=1u;
    offset=(uint8_t)(((first+4u)%7u+7u-week_start)%7u);
    rows=(uint8_t)((offset+count+6u)/7u);
    ref_ui_round_rect(10,45,380,26,12,1);
    for (col=0u;col<7u;++col) {
        wd=(uint8_t)((week_start+col)%7u);red=(uint8_t)(wd==0u || wd==6u);
        left=(int16_t)(10+col*380/7);right=(int16_t)(10+(col+1)*380/7);
        if (plane!=red) ref_ui_rect(left,45,right-left,26,0);
    }
    for (col=0u;col<7u;++col) {
        wd=(uint8_t)((week_start+col)%7u);red=(uint8_t)(wd==0u || wd==6u);
        left=(int16_t)(10+col*380/7);right=(int16_t)(10+(col+1)*380/7);
        if (plane==red) ref_ui_text(weeknames[wd],(left+right-12)/2,52,12,0);
    }
    if (!plane) {
        for (col=1u;col<7u;++col) for (y=73;y<276;y+=6) ref_ui_pixel((int16_t)(10+col*380/7),y,1);
        for (row=1u;row<rows;++row) for (x=10;x<390;x+=6) ref_ui_pixel(x,(int16_t)(72+row*204/rows),1);
    }
    for (n=1u;n<=count;++n) {
        col=(uint8_t)((offset+n-1u)%7u);row=(uint8_t)((offset+n-1u)/7u);
        left=(int16_t)(10+col*380/7);right=(int16_t)(10+(col+1)*380/7);
        top=(int16_t)(72+row*204/rows);bottom=(int16_t)(72+(row+1)*204/rows);
        ref_date_from_days(first+n-1u,&date);policy=ref_day_policy(&date);
        selected=(uint8_t)(n==today.day);
        red=(uint8_t)(date.weekday==0u || date.weekday==6u || policy==1u);
        if (policy==2u) red=0u;
        if (selected && plane) ref_ui_round_rect(left+5,top+2,right-left-10,bottom-top-5,4,1);
        sprintf(s,"%u",(unsigned)n);x=(int16_t)((left+right-ref_ui_text_width(s,16))/2);
        y=(int16_t)(top+3);
        if (selected) {if (plane) ref_ui_text(s,x,y,16,0);}
        else if (plane==red) ref_ui_text(s,x,y,16,1);
        label=ref_day_label(first+n-1u,&date,&accent);
        if (!label) {
            if (date.lunar_day==1u) {
                ref_lunar_text(&date,s);
                x=0;while (s[x]) {if ((uint8_t)s[x]==0xe6u && (uint8_t)s[x+1]==0x9cu && (uint8_t)s[x+2]==0x88u) {s[x+3]=0;break;}++x;}
            } else ref_lunar_day_text(&date,s);
            label=s;
        }
        x=(int16_t)((left+right-ref_ui_text_width(label,12))/2);y=(int16_t)(bottom-15);
        if (selected) {if (plane) ref_ui_text(label,x,y,12,0);}
        else if (plane==(uint8_t)(red || accent)) ref_ui_text(label,x,y,12,1);
        if (policy && !selected && plane==(uint8_t)(policy==1u)) ref_ui_text(policy==1u?"休":"班",right-13,top+2,12,1);
        if (policy && selected) {
            if (!plane) {ref_ui_round_rect(right-17,top+1,15,15,7,1);ref_ui_text(policy==1u?"休":"班",right-15,top+3,12,0);}
            else ref_ui_round_rect(right-17,top+1,15,15,7,0);
        }
    }
}
