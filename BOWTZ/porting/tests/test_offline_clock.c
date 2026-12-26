#include <assert.h>
#include "tl_common.h"
#include "main.h"
#include "battery.h"
#include "inktag_telink_ble.h"
#include "inktag_protocol_core.h"
#include "ble_lifecycle.inc"

uint8_t my_EPD_BLE_CCC[2],force_refresh_flag,mac_public[6];
uint8_t inktag_device_name_plain[18]="IKT_TL_123456",inktag_device_name_length=13u;
settings_struct settings={.refresh_minutes=1};
static uint32_t tick;
static unsigned mask,outputs[PIN_COUNT],levels[PIN_COUNT],inputs[PIN_COUNT];
static unsigned shift,bits,command,update,fast,full,resets,black_bytes;
static uint8_t reply[64];
static uint32_t bw_hash,last_hash;
uint32_t clock_time(void) {return tick;}
void bls_pm_setSuspendMask(unsigned value) {mask=value;}
unsigned bls_att_pushNotifyData(uint16_t h,uint8_t *data,int len)
{
    assert(h==EPD_BLE_CMD_OUT_DP_H && len>0 && len<=(int)sizeof(reply));
    if (data[1]) memcpy(reply,data,len);
    return BLE_SUCCESS;
}
void init_flash(void) {}
uint8_t bowtz_ble_name_suffix_load(uint8_t suffix[6]) {(void)suffix;return 0;}
uint8_t bowtz_ble_name_suffix_store(const uint8_t suffix[6]) {(void)suffix;return 0;}
uint8_t bowtz_ble_apply_suffix(const uint8_t suffix[6]) {(void)suffix;return 0;}
void init_ble(void) {}
void save_settings_to_flash(void) {}
void ble_update_telemetry(void) {}
void battery_init(void) {}
uint8_t battery_poll(uint32_t t) {return 0;}
const battery_reading_t *battery_get_reading(void) {static const battery_reading_t b={3000,2500,90,3};return &b;}
uint8_t get_battery_level(uint16_t mv) {return 90;}
uint8_t bowtz_voltage_checkpoint_load(uint32_t *t,uint16_t *mv) {return 0;}
uint8_t bowtz_voltage_checkpoint_store(uint32_t t,uint16_t mv) {return 1;}
void bowtz_rgb_led_init(void) {}
void bowtz_rgb_led_set_channels(uint8_t m) {}
void bowtz_rgb_led_all_off(void) {}
void bowtz_ota_recovery_init(void) {}
void bowtz_ota_running_image(uint32_t *size,uint32_t *crc) {*size=0;*crc=0;}
uint8_t bowtz_ota_recovery_active(void) {return 0;}
uint8_t bowtz_ota_recovery_enter(void) {return 0;}
uint8_t bowtz_ota_recovery_schedule_reboot(void) {return 0;}
uint8_t bowtz_ota_recovery_cancel_entry(void) {return 0;}
uint8_t bowtz_ota_recovery_process(void) {return 0;}
uint8_t bowtz_ota_recovery_transfer_started(void) {return 0;}
uint8_t inktag_ota_ui_process(uint8_t active) {return 0;}
void inktag_ota_ui_recovery_start(void) {}

int gpio_is_output_en(unsigned pin) {return outputs[pin];}
void gpio_set_input_en(unsigned pin,unsigned on) {inputs[pin]=on;}
void gpio_set_output_en(unsigned pin,unsigned on)
{
    if (on && pin==EPD_RESET && !levels[pin]) ++resets;
    outputs[pin]=on;
}
int gpio_read(unsigned pin) {return 0;}
void gpio_write(unsigned pin,unsigned value)
{
    unsigned prev=levels[pin];
    levels[pin]=value;
    if (pin==EPD_RESET && outputs[pin] && !value) ++resets;
    if (pin!=EPD_CLK || !value || prev || !outputs[EPD_CLK] || !outputs[EPD_MOSI] ||
        !outputs[EPD_DC] || !outputs[EPD_CS] || levels[EPD_CS]) return;
    shift=(shift<<1)|levels[EPD_MOSI];
    if (++bits!=8) return;
    if (!levels[EPD_DC]) {
        command=shift;
        if (command==0x24) {black_bytes=0;bw_hash=0xffffffffu;}
        if (command==0x20 && update==0xc7) {
            assert(black_bytes==14800 && bw_hash!=last_hash);
            assert(inputs[EPD_BUSY] && outputs[EPD_RESET] && levels[EPD_RESET]);
            last_hash=bw_hash;
            ++fast;
        }
        if (command==0x20 && update==0xf7) ++full;
    } else if (command==0x22) update=shift;
    else if (command==0x24) {
        ++black_bytes;
        bw_hash=(bw_hash^shift)*16777619u;
    }
    bits=shift=0;
}
static void request(uint8_t op,const uint8_t *data,unsigned n)
{
    rf_packet_att_write_t req={0};
    req.l2capLen=n+6;req.value=op;req.tail[0]=5;req.tail[1]=0x10;
    memcpy(req.tail+2,data,n);reply[0]=0;
    inktag_telink_ble_write(&req);main_loop();
    if (op==INKTAG_CMD_TRANSFER_COMMIT) main_loop();
    if (reply[0]!=op || reply[1]!=5 || reply[2]) printf("op=%u reply=%u %u %u busy=%u\n",op,reply[0],reply[1],reply[2],epd_update_state);
    assert(reply[0]==op && reply[1]==5 && reply[2]==0);
}
static void select_page(uint32_t when,uint8_t mode)
{
    uint8_t data[7]={0};
    inktag_write_u32_le(data,when);
    request(INKTAG_CMD_SET_TIME,data,7);
    if (epd_update_state) {tick+=4000000u;main_loop();assert(!epd_update_state);}
    request(INKTAG_CMD_SET_DISPLAY_MODE,&mode,1);
    main_loop();main_loop();
    assert(!epd_update_state);
}
static void advance(unsigned seconds)
{
    for(unsigned i=0;i<seconds*4;i++) {
        tick+=4000000u;
        if (!ble_get_connected() && (mask & DEEPSLEEP_RETENTION_ADV)) {
            memset(outputs,0,sizeof(outputs));memset(inputs,0,sizeof(inputs));
            memset(levels,0,sizeof(levels));
            user_init_deepRetn();
        }
        main_loop();
    }
}
int main(void)
{
    setbuf(stdout,NULL);
    uint32_t start=1766664000u/3600u*3600u+28u*60u+58u;
    tick=UINT32_MAX-20000000u;
    user_init_normal();
    ble_connect_callback(0,0,0);my_EPD_BLE_CCC[0]=1;
    select_page(start,INKTAG_DISPLAY_MODE_CLOCK);
    advance(3);assert(fast==1 && full>=1 && get_time()==start+3);
    unsigned initial_full=full;
    unsigned connected_fast=fast;
    ble_disconnect_callback(0,0,0);advance(2);
    assert(fast==connected_fast && (mask & DEEPSLEEP_RETENTION_ADV));
    unsigned f=fast,r=resets,draws=settings.refresh_count;
    advance(360);
    printf("Offline elapsed=%u s, scheduled=%u, C7 on enabled pins=%u, F7=%u, reset pulses=%u\n",
        (unsigned)(get_time()-start-5), (unsigned)(settings.refresh_count-draws),fast-f,full-initial_full,resets-r);
    assert(get_time()==start+365 && settings.refresh_count==draws+6);
    assert(fast==f+6 && full==initial_full && resets==r);
    ble_connect_callback(0,0,0);my_EPD_BLE_CCC[0]=1;
    select_page(start/86400u*86400u+86395u,INKTAG_DISPLAY_MODE_CALENDAR);
    ble_disconnect_callback(0,0,0);advance(2);draws=settings.refresh_count;
    advance(5);assert(settings.refresh_count==draws+1);
    ble_connect_callback(0,0,0);my_EPD_BLE_CCC[0]=1;
    uint8_t descriptor[20]={INKTAG_TRANSFER_OBJECT_DIRECT_FRAME,2,2,1};
    uint8_t chunk[244]={0};
    uint32_t crc=0xffffffffu;
    for(unsigned i=0;i<125;++i) crc=inktag_crc32_update(crc,chunk+4,240);
    inktag_write_u32_le(descriptor+4,30000);
    inktag_write_u32_le(descriptor+8,~crc);
    inktag_write_u32_le(descriptor+12,15000);
    inktag_write_u32_le(descriptor+16,15000);
    request(INKTAG_CMD_TRANSFER_BEGIN,descriptor,20);
    assert(inktag_telink_auto_refresh_held());
    for(unsigned i=0;i<125;++i){
        inktag_write_u32_le(chunk,i*240);
        request(INKTAG_CMD_TRANSFER_WRITE,chunk,sizeof(chunk));
    }
    request(INKTAG_CMD_TRANSFER_COMMIT,chunk,0);
    assert(inktag_telink_static_display_active());
    ble_disconnect_callback(0,0,0);draws=settings.refresh_count;advance(125);
    assert(settings.refresh_count==draws);
    ble_connect_callback(0,0,0);my_EPD_BLE_CCC[0]=1;
    uint8_t clear[]={INKTAG_DISPLAY_MODE_CLEAR,1};
    request(INKTAG_CMD_SET_DISPLAY_MODE,clear,2);main_loop();main_loop();
    ble_disconnect_callback(0,0,0);draws=settings.refresh_count;advance(125);
    assert(settings.refresh_count==draws);
    puts("Native BLE clock -> retention -> 6 minutes incl. 29 -> 30 boundary, calendar midnight, static hold: PASS");
}
