#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "time.h"
extern uint32_t one_second_trimmed;
static uint32_t ticks;
uint32_t clock_time(void) { return ticks; }
int main(void)
{
    init_time();
    assert(get_time()==0u && one_second_trimmed==16000000u);
    ticks=32000000u; handler_time(); assert(get_time()==2u);
    ticks+=80000000u; handler_time(); assert(get_time()==7u);
    set_time(1710000000u); ticks+=15999999u; handler_time();
    assert(get_time()==1710000000u);
    ++ticks; handler_time(); assert(get_time()==1710000001u);
    ticks+=3u*16000000u; handler_time(); assert(get_time()==1710000004u);
    puts("timekeeper drift trim, missed-second catch-up and sync phase reset: PASS");
    return 0;
}
