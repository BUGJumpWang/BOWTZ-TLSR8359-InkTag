#include <stdint.h>
#include "reference_calendar.h"
#include "reference_calendar_data.h"

static const char *const digits[11] = {"〇","一","二","三","四","五","六","七","八","九","十"};
static const char *const months[12] = {"正","二","三","四","五","六","七","八","九","十","冬","腊"};
static const char *const stems[10] = {"甲","乙","丙","丁","戊","己","庚","辛","壬","癸"};
static const char *const branches[12] = {"子","丑","寅","卯","辰","巳","午","未","申","酉","戌","亥"};
static const char *const animals[12] = {"鼠","牛","虎","兔","龙","蛇","马","羊","猴","鸡","狗","猪"};
static const char *const terms[24] = {"小寒","大寒","立春","雨水","惊蛰","春分","清明","谷雨","立夏","小满","芒种","夏至","小暑","大暑","立秋","处暑","白露","秋分","寒露","霜降","立冬","小雪","大雪","冬至"};

static char *append(char *to, const char *from)
{
    while (*from) *to++ = *from++;
    *to = 0;
    return to;
}

static uint8_t leap(uint16_t year)
{
    return (uint8_t)(year % 4u == 0u && (year % 100u != 0u || year % 400u == 0u));
}

uint8_t ref_month_days(uint16_t year, uint8_t month)
{
    static const uint8_t sizes[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (month < 1u || month > 12u) return 0u;
    return (uint8_t)(sizes[month-1u] + (month == 2u ? leap(year) : 0u));
}

uint32_t ref_date_days(uint16_t year, uint8_t month, uint8_t day)
{
    int32_t y = year - (month <= 2u);
    int32_t era = y / 400;
    uint32_t yoe = (uint32_t)(y - era * 400);
    uint32_t mp = month > 2u ? month - 3u : month + 9u;
    return (uint32_t)(era * 146097 + (int32_t)(yoe*365u + yoe/4u - yoe/100u + (153u*mp+2u)/5u + day-1u) - 719468);
}

static void gregorian(uint32_t days, ref_date_t *d)
{
    int32_t z = (int32_t)days + 719468;
    int32_t era = z / 146097;
    uint32_t doe = (uint32_t)(z - era*146097);
    uint32_t yoe = (doe-doe/1460u+doe/36524u-doe/146096u)/365u;
    uint32_t doy = doe - (365u*yoe+yoe/4u-yoe/100u);
    uint32_t mp = (5u*doy+2u)/153u;
    d->day = (uint8_t)(doy-(153u*mp+2u)/5u+1u);
    d->month = (uint8_t)(mp<10u ? mp+3u : mp-9u);
    d->year = (uint16_t)((int32_t)yoe+era*400+(d->month<=2u));
}

void ref_date_from_days(uint32_t days, ref_date_t *d)
{
    ref_date_t thursday;
    uint8_t index, slot, month, length;
    uint32_t remain;
    gregorian(days,d);
    d->weekday = (uint8_t)((days+4u)%7u);
    gregorian(days+3u-(days+3u)%7u,&thursday);
    d->iso_week = (uint8_t)((days+3u-(days+3u)%7u-ref_date_days(thursday.year,1u,1u))/7u+1u);
    d->lunar_valid=0u; d->lunar_year=0u; d->lunar_month=0u; d->lunar_day=0u; d->lunar_leap=0u;
    if (d->year<2000u || d->year>2099u) return;
    index=(uint8_t)(d->year-1999u);
    if (days < ref_lunar_years[index].new_year) --index;
    remain=days-ref_lunar_years[index].new_year;
    month=1u;
    for (slot=0u;slot<13u;++slot) {
        length=(uint8_t)(29u+((ref_lunar_years[index].month_bits>>slot)&1u));
        if (remain < length) {
            d->lunar_year=(uint16_t)(1999u+index); d->lunar_month=month;
            d->lunar_day=(uint8_t)(remain+1u); d->lunar_valid=1u; return;
        }
        remain-=length;
        if (month==ref_lunar_years[index].leap && !d->lunar_leap) d->lunar_leap=1u;
        else { ++month; d->lunar_leap=0u; }
    }
}

void ref_lunar_day_text(const ref_date_t *d, char *text)
{
    char *p=text; uint8_t n=d->lunar_day;
    *text=0;
    if (!d->lunar_valid) {append(text,"--");return;}
    if (n==10u) {append(text,"初十");return;}
    if (n==20u) {append(text,"二十");return;}
    if (n==30u) {append(text,"三十");return;}
    p=append(p,n<10u?"初":n<20u?"十":"廿");
    append(p,digits[n%10u]);
}

void ref_lunar_text(const ref_date_t *d, char *text)
{
    char *p=text; *p=0;
    if (!d->lunar_valid) {append(text,"农历暂缺");return;}
    if (d->lunar_leap) p=append(p,"闰");
    p=append(p,months[d->lunar_month-1u]); p=append(p,"月");
    ref_lunar_day_text(d,p);
}

void ref_lunar_year_text(const ref_date_t *d, char *text)
{
    char *p=text; uint16_t y=d->lunar_year; *p=0;
    if (!d->lunar_valid) return;
    p=append(p,stems[(y-4u)%10u]);p=append(p,branches[(y-4u)%12u]);
    p=append(p,animals[(y-4u)%12u]);append(p,"年");
}

uint8_t ref_day_policy(const ref_date_t *d)
{
    uint8_t i; uint16_t md=(uint16_t)(d->month*100u+d->day);
    if (d->year!=2026u) return 0u;
    for (i=0;i<REF_HOLIDAY_COUNT;++i)
        if (ref_holidays_2026[i].month_day==md) return ref_holidays_2026[i].work?2u:1u;
    return 0u;
}

static const char *term_on(uint32_t days, const ref_date_t *d)
{
    uint8_t i; uint32_t n;
    if (d->year<2000u || d->year>2100u) return 0;
    n=days-ref_date_days(d->year,1u,1u);
    for (i=0;i<24u;++i) if (ref_solar_term_days[d->year-2000u][i]==n) return terms[i];
    return 0;
}

const char *ref_day_label(uint32_t days, const ref_date_t *d, uint8_t *accent)
{
    const char *term; uint16_t md=(uint16_t)(d->month*100u+d->day);
    *accent=1u;
    switch (md) {
    case 101:return "元旦"; case 214:return "情人节"; case 308:return "妇女节";
    case 501:return "劳动节"; case 504:return "青年节"; case 601:return "儿童节";
    case 701:return "建党节"; case 801:return "建军节"; case 910:return "教师节";
    case 1001:return "国庆节"; case 1225:return "圣诞节";
    default:break;
    }
    if (d->lunar_valid && !d->lunar_leap) {
        md=(uint16_t)(d->lunar_month*100u+d->lunar_day);
        switch (md) {
        case 101:return "春节"; case 115:return "元宵节"; case 202:return "龙抬头";
        case 505:return "端午节"; case 707:return "七夕"; case 715:return "中元节";
        case 815:return "中秋节"; case 909:return "重阳节"; case 1208:return "腊八节";
        default:break;
        }
        if (d->lunar_month==12u && days+1u==ref_lunar_years[d->lunar_year-1999u+1u].new_year) return "除夕";
    }
    term=term_on(days,d); if (term) return term;
    *accent=0u; return 0;
}

const char *ref_next_term(uint32_t days, uint16_t *remaining)
{
    ref_date_t d; uint8_t i; uint32_t jan,when;
    gregorian(days,&d); *remaining=0u;
    if (d.year<2000u || d.year>2099u) return 0;
    jan=ref_date_days(d.year,1u,1u);
    for (i=0u;i<24u;++i) {
        when=jan+ref_solar_term_days[d.year-2000u][i];
        if (when>=days) {*remaining=(uint16_t)(when-days);return terms[i];}
    }
    *remaining=(uint16_t)(ref_date_days(d.year+1u,1u,1u)+ref_solar_term_days[d.year+1u-2000u][0]-days);
    return terms[0];
}
