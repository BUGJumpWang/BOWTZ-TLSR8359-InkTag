#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "epd.h"
#include "epd_calendar.h"

static uint32_t dispatched_time;
static uint8_t dispatched_connected,dispatched_week_start,dispatch_count;

void epd_display_calendar(uint32_t local_unix_time,uint8_t ble_connected,uint8_t week_start)
{
    dispatched_time=local_unix_time;
    dispatched_connected=ble_connected;
    dispatched_week_start=week_start;
    ++dispatch_count;
}

int main(void)
{
    epd_calendar_display(1794475200u,1u,0u);
    assert(dispatch_count==1u && dispatched_time==1794475200u &&
           dispatched_connected==1u && dispatched_week_start==0u);
    epd_calendar_display(1794475260u,0u,6u);
    assert(dispatch_count==2u && dispatched_time==1794475260u &&
           dispatched_connected==0u && dispatched_week_start==6u);
    puts("BOWTZ Chinese calendar dispatcher: page/time/week-start forwarding: PASS");
    return 0;
}
