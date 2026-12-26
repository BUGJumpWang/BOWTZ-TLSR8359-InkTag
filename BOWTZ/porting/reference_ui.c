#include <stdint.h>
#include <stdio.h>
#include "tl_common.h"
#include "epd.h"
#include "reference_ui.h"
#include "reference_ui_font.h"
#include "ota_ui_font.h"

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

static void ref_ui_voltage_text(const battery_reading_t *reading,char *text)
{
    if (reading && (reading->valid & BATTERY_READING_VOLTAGE_VALID))
        sprintf(text,"%u.%02uV",(unsigned)(reading->voltage_mv/1000u),(unsigned)((reading->voltage_mv%1000u)/10u));
    else sprintf(text,"--V");
}

static void ref_ui_voltage_status(const battery_reading_t *reading)
{
    char text[16];
    ref_ui_voltage_text(reading,text);
    ref_ui_text(text,(int16_t)(359-ref_ui_text_width(text,12u)),9,12u,1u);
    battery(0u,reading);
}

static void ref_ui_panel_text(const battery_reading_t *reading,char *text)
{
    if (reading && (reading->valid & REF_UI_PANEL_TEMPERATURE_VALID))
        sprintf(text,"%d℃",(int)(reading->temperature_centi_c/100));
    else sprintf(text,"--℃");
}

void ref_ui_telemetry_text(const battery_reading_t *reading,char *text)
{
    char temp[16],voltage[16];
    ref_ui_panel_text(reading,temp);
    ref_ui_voltage_text(reading,voltage);
    sprintf(text,"%s %s",temp,voltage);
}

static void ref_ui_logo_draw(int16_t x,int16_t y)
{
    static const uint8_t glyphs[6][7]={
        {0x1fu,0x04u,0x04u,0x04u,0x04u,0x04u,0x1fu},
        {0x11u,0x19u,0x19u,0x15u,0x13u,0x13u,0x11u},
        {0x11u,0x12u,0x14u,0x18u,0x14u,0x12u,0x11u},
        {0x1fu,0x04u,0x04u,0x04u,0x04u,0x04u,0x04u},
        {0x0eu,0x11u,0x11u,0x1fu,0x11u,0x11u,0x11u},
        {0x0eu,0x11u,0x10u,0x17u,0x11u,0x11u,0x0fu}
    };
    uint8_t ch,row,col;
    for (ch=0u;ch<6u;++ch)
        for (row=0u;row<7u;++row)
            for (col=0u;col<5u;++col)
                if (glyphs[ch][row]&(uint8_t)(0x10u>>col))
                    ref_ui_pixel(x+ch*6u+col,y+row,1u);
}

void ref_ui_logo(uint8_t plane,int16_t x,int16_t y,uint8_t size)
{
    (void)size;
    if (!plane) return;
    /* Plain one-pixel rectangular outline. */
    ref_ui_rect(x,y,42,1,1u);
    ref_ui_rect(x,y+12,42,1,1u);
    ref_ui_rect(x,y,1,13,1u);
    ref_ui_rect(x+41,y,1,13,1u);
    ref_ui_logo_draw(x+4,y+3);
}

static void ref_ui_footer_identity(int16_t x,int16_t y)
{
    char text[20]="[IKT-TL-000000]";
    uint8_t i;
    for(i=0u;i<6u;++i) text[8u+i]=(char)inktag_device_name_plain[7u+i];
    ref_ui_text(text,x,y,12u,1u);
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
    if (!plane) ref_ui_voltage_status(reading);
    term=ref_next_term(days,&remaining);
    if (term) {
        sprintf(s,"%u天",(unsigned)remaining);
        width=ref_ui_text_width("距",12)+ref_ui_text_width(term,16)+ref_ui_text_width(s,12)+6;
        x=(int16_t)(389-width);colored_text(plane,0,"距",x,30,12);x+=15;
        colored_text(plane,1,term,x,25,16);x+=ref_ui_text_width(term,16)+3;
        colored_text(plane,0,s,x,30,12);
    }
    if (!plane) ref_ui_footer_identity(10,283);
    ref_ui_logo(plane,346,283,12u);
}

void ref_ui_clock_frame(uint8_t plane,uint32_t unix_time,const battery_reading_t *reading)
{
    ref_date_t date;uint32_t days=unix_time/86400u;char s[40];const char *term;
    uint16_t remaining;int16_t x,width;
    static const char *const weekdays[7]={"日","一","二","三","四","五","六"};
    if (plane) return;
    ref_date_from_days(days,&date);
    ref_ui_rect(0,0,400,1,1);ref_ui_rect(0,299,400,1,1);
    ref_ui_rect(0,0,1,300,1);ref_ui_rect(399,0,1,300,1);
    ref_ui_rect(10,44,380,1,1);ref_ui_rect(10,279,380,1,1);
    sprintf(s,"%04u",(unsigned)date.year);ref_ui_text(s,9,4,16u,1u);
    ref_ui_text("年",52,7,12u,1u);sprintf(s,"%u",(unsigned)date.month);
    ref_ui_text(s,date.month>=10u?64:67,4,16u,1u);ref_ui_text("月",82,7,12u,1u);
    sprintf(s,"%02u",(unsigned)date.day);ref_ui_text(s,95,4,16u,1u);ref_ui_text("日",119,7,12u,1u);
    ref_ui_text("[",141,7,12u,1u);sprintf(s,"%02u",(unsigned)date.iso_week);
    ref_ui_text(s,148,8,12u,1u);ref_ui_text("周]",163,7,12u,1u);
    ref_ui_text("星期",9,27,12u,1u);ref_ui_text(weekdays[date.weekday],35,27,12u,1u);
    ref_lunar_year_text(&date,s);
    if (date.lunar_valid) {char piece[7];uint8_t i;
        for(i=0u;i<4u;++i){piece[0]=s[i*3u];piece[1]=s[i*3u+1u];piece[2]=s[i*3u+2u];piece[3]=0;ref_ui_text(piece,57+i*13,27,12u,1u);}}
    ref_lunar_text(&date,s);ref_ui_text(s,117,27,12u,1u);
    ref_ui_panel_text(reading,s);
    ref_ui_text(s,(int16_t)(321-ref_ui_text_width(s,12u)),9,12u,1u);
    ref_ui_voltage_status(reading);
    term=ref_next_term(days,&remaining);
    if(term){sprintf(s,"%u天",(unsigned)remaining);width=ref_ui_text_width("距",12u)+ref_ui_text_width(term,16u)+ref_ui_text_width(s,12u)+6;
        x=(int16_t)(389-width);ref_ui_text("距",x,30,12u,1u);x+=15;ref_ui_text(term,x,25,16u,1u);
        x+=(int16_t)(ref_ui_text_width(term,16u)+3);ref_ui_text(s,x,30,12u,1u);}
    ref_ui_footer_identity(10,283);ref_ui_logo(1u,346,283,12u);
}

void ref_ui_device_info_frame(uint8_t plane,const battery_reading_t *reading,
                              const uint8_t mac[6],uint32_t fw_version)
{
    char text[24];
    if (plane) {
        ref_ui_text("DEVICE INFO",10,6,16u,1u);
        ref_ui_logo(1u,346,283,12u);
        return;
    }
    ref_ui_rect(0,0,400,1,1);ref_ui_rect(0,299,400,1,1);
    ref_ui_rect(0,0,1,300,1);ref_ui_rect(399,0,1,300,1);
    ref_ui_rect(10,36,380,1,1);ref_ui_rect(10,279,380,1,1);
    ref_ui_voltage_status(reading);
    ref_ui_text("DEVICE NAME",18,60,12u,1u);
    ref_ui_text((const char *)inktag_device_name_plain,18,78,16u,1u);
    ref_ui_text("BLUETOOTH MAC",18,113,12u,1u);
    sprintf(text,"%02X:%02X:%02X:%02X:%02X:%02X",(unsigned)mac[5],(unsigned)mac[4],
            (unsigned)mac[3],(unsigned)mac[2],(unsigned)mac[1],(unsigned)mac[0]);
    ref_ui_text(text,18,131,16u,1u);
    ref_ui_text("FIRMWARE",18,166,12u,1u);
    sprintf(text,"v%u.%u.%u",(unsigned)((fw_version>>16)&0xffu),
            (unsigned)((fw_version>>8)&0xffu),(unsigned)(fw_version&0xffu));
    ref_ui_text(text,18,184,16u,1u);
    ref_ui_text("TLSR8359 / 400x300 BWR",18,236,12u,1u);
    ref_ui_footer_identity(10,283);
}


static void ref_ui_transfer_frame(uint8_t recovery,uint8_t plane,uint8_t percent,
                                 uint32_t received_bytes,uint32_t total_bytes,
                                 uint8_t total_known,uint8_t failed,
                                 const battery_reading_t *reading)
{
    char text[40];int16_t x,width;uint16_t fill;
    if (plane) {if(recovery)ref_ui_logo(1u,178,64,12u);return;}
    ref_ui_rect(0,0,400,1,1);ref_ui_rect(0,299,400,1,1);
    ref_ui_rect(0,0,1,300,1);ref_ui_rect(399,0,1,300,1);
    ref_ui_rect(10,48,380,1,1);ref_ui_rect(10,270,380,1,1);
    ref_ui_telemetry_text(reading,text);
    x=(int16_t)(359-ref_ui_text_width(text,12u));ref_ui_text(text,x,9,12u,1u);
    battery(0u,reading);
    width=ref_ui_text_width(recovery?"INKTAG RECOVERY":"FIRMWARE UPDATE",16u);
    x=(int16_t)((400-width)/2);
    ref_ui_text(recovery?"INKTAG RECOVERY":"FIRMWARE UPDATE",x,22,16u,1u);
    if (recovery && !failed && !total_known)
        ref_ui_text("SELECT FULL FIRMWARE",40,105,12u,1u);
    else ref_ui_text(failed?"UPDATE FAILED":total_known?"WRITING FIRMWARE":"PREPARING TRANSFER",40,105,12u,1u);
    ref_ui_rect(40,132,320,28,1u);
    ref_ui_rect(44,136,312,20,0u);
    fill=(uint16_t)(312u*(percent>100u?100u:percent)/100u);
    if (fill>=5u) ref_ui_rect(44,136,(int16_t)fill,20,1u);
    if (total_known) sprintf(text,"%u%%",(unsigned)percent);
    else sprintf(text,"WAITING");
    width=ref_ui_text_width(text,16u);x=(int16_t)((400-width)/2);ref_ui_text(text,x,174,16u,1u);
    if (total_known) sprintf(text,"%u / %u KB",(unsigned)(received_bytes/1024u),(unsigned)(total_bytes/1024u));
    else sprintf(text,"%u KB RECEIVED",(unsigned)(received_bytes/1024u));
    width=ref_ui_text_width(text,12u);x=(int16_t)((400-width)/2);ref_ui_text(text,x,211,12u,1u);
    ref_ui_text(recovery?"CHOOSE A COMPLETE FIRMWARE BIN":"INKTAG APP V2",recovery?105:140,278,12u,1u);
}

void ref_ui_ota_frame(uint8_t plane,uint8_t percent,uint32_t received_bytes,
                      uint32_t total_bytes,uint8_t total_known,uint8_t failed,
                      const battery_reading_t *reading)
{
    ref_ui_transfer_frame(0u,plane,percent,received_bytes,total_bytes,total_known,failed,reading);
}

static int16_t ota_text(const char *s,int16_t x,int16_t y)
{
    int16_t start=x;
    while(*s){
        uint16_t code=next_code(&s);
        unsigned i;
        for(i=0;i<sizeof(ota_glyphs)/sizeof(ota_glyphs[0]);++i){
            const ref_glyph_t *g=ota_glyphs+i;
            if(g->code==code){
                if(y>=0){
                    uint8_t row,col,stride=(uint8_t)((g->width+7u)/8u);
                    const uint8_t *bits=ota_bitmap+g->offset;
                    for(row=0;row<OTA_GLYPH_HEIGHT;row++,bits+=stride)
                        for(col=0;col<g->width;col++)
                            if(bits[col>>3]&(0x80u>>(col&7u))) ref_ui_pixel(x+col,y+row,1u);
                }
                x+=g->width+3;
                break;
            }
        }
    }
    return x>start?(int16_t)(x-start-3):0;
}

static void ota_center(const char *text,int16_t center,int16_t y)
{
    ota_text(text,(int16_t)(center-ota_text(text,0,-1)/2),y);
}

static void ota_step(const char *label,int16_t y,uint8_t done)
{
    int16_t i;
    ref_ui_rect(20,y,22,22,1u);
    ref_ui_rect(22,y+2,18,18,0u);
    if(done){
        for(i=0;i<5;i++) ref_ui_rect(24+i,y+10+i,3,3,1u);
        for(i=0;i<9;i++) ref_ui_rect(28+i,y+14-i,3,3,1u);
    }
    ota_text(label,56,y);
}

void ref_ui_ota_frame_text(uint8_t plane,uint8_t percent,uint32_t received_bytes,
                           uint32_t total_bytes,uint8_t total_known,const char *message,
                           const battery_reading_t *reading)
{
    static const char *const marks[]={"20%","40%","60%","80%","100%"};
    char text[40];
    uint8_t i,ready,complete,failed;
    uint32_t size=total_known?total_bytes:received_bytes;
    if(plane) return;
    failed=(uint8_t)(message && !strcmp(message,"UPDATE FAILED"));
    complete=(uint8_t)(!failed && total_known && percent==100u);
    ready=(uint8_t)(total_known || (!failed && received_bytes!=0u));
    ota_text("INKTAG OTA",20,12);
    ref_ui_telemetry_text(reading,text);
    ota_text(text,(int16_t)(380-ota_text(text,0,-1)),12);
    ref_ui_rect(20,44,360,2,1u);
    ota_step("RECEIVING FIRMWARE",60,ready);
    if(ready){
        ota_step("READY TO WRITE",96,total_known);
        sprintf(text,"%u KiB",(unsigned)((size+512u)/1024u));
        ota_text(text,(int16_t)(380-ota_text(text,0,-1)),96);
    }
    if(total_known) ota_step("VERIFYING FIRMWARE",132,complete);
    for(i=0;i<5u;i++){
        int16_t x=(int16_t)(20+74*i);
        ref_ui_rect(x,172,64,26,1u);
        if(!total_known || percent<20u*(i+1u)) ref_ui_rect(x+2,174,60,22,0u);
        ota_center(marks[i],x+32,208);
    }
    ref_ui_rect(20,244,360,2,1u);
    if(complete || failed) ota_center(message,200,260);
}

void ref_ui_recovery_frame(uint8_t plane,uint8_t percent,uint32_t received_bytes,
                           uint32_t total_bytes,uint8_t total_known,uint8_t failed,
                           const battery_reading_t *reading)
{
    ref_ui_transfer_frame(1u,plane,percent,received_bytes,total_bytes,total_known,failed,reading);
}

/* Local seven-segment artwork. Match the measured WZBZ glyph metrics and
 * layout without embedding glyph bitmap bytes from the reference binary. */
enum { CLOCK_FACE_Y=83, CLOCK_FACE_HEIGHT=120, CLOCK_COLON_SIZE=13 };
typedef struct { int8_t x,y; } clock_point_t;

static uint8_t clock_edge_x(const clock_point_t *edge,uint8_t count,uint8_t row)
{
    uint8_t i;
    for (i=1u;i<count;++i) if (row<=(uint8_t)edge[i].y) {
        int16_t dy=(int16_t)(edge[i].y-edge[i-1u].y);
        int16_t dx=(int16_t)(edge[i].x-edge[i-1u].x);
        return (uint8_t)(edge[i-1u].x+((int16_t)(row-edge[i-1u].y)*dx)/dy);
    }
    return (uint8_t)edge[count-1u].x;
}

static void clock_stroke(int16_t x,int16_t y,uint8_t first,uint8_t last,
                         const clock_point_t *left,uint8_t nl,const clock_point_t *right,uint8_t nr,
                         uint8_t mirror)
{
    uint8_t row;
    for (row=first;row<=last;++row) {
        uint8_t lo=clock_edge_x(left,nl,row),hi=clock_edge_x(right,nr,row);
        if (hi>=lo) ref_ui_rect(x+lo,y+(mirror?CLOCK_FACE_HEIGHT-1u-row:row),hi-lo+1u,1,1);
    }
}

#define CLOCK_STROKE(first,last,left,right,mirror) \
    clock_stroke(x,y,first,last,left,sizeof(left)/sizeof(left[0]), \
                 right,sizeof(right)/sizeof(right[0]),mirror)

static void clock_digit(uint8_t digit,int16_t x,int16_t y)
{
    static const uint8_t masks[10]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f};
    static const clock_point_t top_l[]={{7,0},{2,3},{0,7},{12,12}};
    static const clock_point_t top_r[]={{57,0},{52,12}};
    static const clock_point_t mid_l[]={{12,54},{7,60},{12,66}};
    static const clock_point_t mid_r[]={{56,54},{62,60},{56,66}};
    static const clock_point_t ul_l[]={{0,12},{0,54},{3,56}};
    static const clock_point_t ul_r[]={{2,12},{12,16},{12,47},{3,56}};
    static const clock_point_t four_ul_l[]={{0,1},{0,54},{3,56}};
    static const clock_point_t four_ul_r[]={{1,1},{8,5},{12,13},{12,47},{3,56}};
    static const clock_point_t ur_l[]={{61,0},{56,12},{56,47},{66,57}};
    static const clock_point_t ur_r[]={{62,0},{67,4},{69,8},{69,53},{66,57}};
    static const clock_point_t one_l[]={{5,0},{0,13},{0,48},{9,57}};
    static const clock_point_t one_r[]={{6,0},{11,4},{13,8},{13,54},{10,57}};
    uint8_t mask=masks[digit];
    if (digit==1u) {
        CLOCK_STROKE(0u,57u,one_l,one_r,0u);
        CLOCK_STROKE(0u,57u,one_l,one_r,1u);
        return;
    }
    if (mask&1u) CLOCK_STROKE(0u,12u,top_l,top_r,0u);
    if (mask&2u) CLOCK_STROKE(0u,57u,ur_l,ur_r,0u);
    if (mask&4u) CLOCK_STROKE(0u,57u,ur_l,ur_r,1u);
    if (mask&8u) CLOCK_STROKE(0u,12u,top_l,top_r,1u);
    if (mask&16u) CLOCK_STROKE(12u,56u,ul_l,ul_r,1u);
    if (digit==4u) CLOCK_STROKE(1u,56u,four_ul_l,four_ul_r,0u);
    else if (mask&32u) CLOCK_STROKE(12u,56u,ul_l,ul_r,0u);
    if (mask&64u) CLOCK_STROKE(54u,66u,mid_l,mid_r,0u);
}
#undef CLOCK_STROKE

void ref_ui_clock_digits(uint32_t unix_time)
{
    uint32_t sod=unix_time%86400u;
    uint8_t hh=(uint8_t)(sod/3600u),mm=(uint8_t)((sod/60u)%60u);
    uint8_t n[4]={hh/10u,hh%10u,mm/10u,mm%10u};
    static const int16_t cells[4]={12,98,216,302};
    uint8_t i;
    for (i=0u;i<4u;++i) {
        int16_t width=n[i]==1u?14:70;
        clock_digit(n[i],(int16_t)(cells[i]+(86-width)/2),CLOCK_FACE_Y);
    }
    ref_ui_rect(193,CLOCK_FACE_Y+27,CLOCK_COLON_SIZE,CLOCK_COLON_SIZE,1);
    ref_ui_rect(193,CLOCK_FACE_Y+80,CLOCK_COLON_SIZE,CLOCK_COLON_SIZE,1);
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
