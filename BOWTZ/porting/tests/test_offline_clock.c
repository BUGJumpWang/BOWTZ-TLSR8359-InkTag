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
static uint8_t reply[247];
#if BOWTZ_GALLERY_STORE_ENABLE
#define GALLERY_BASE_TEST 0x30000ul
static uint8_t gallery_flash[65536];
void flash_read_mid(uint8_t *id) {id[0]=0xc8u;id[1]=0x60u;id[2]=0x13u;}
static uint8_t *gallery_addr(unsigned long addr,unsigned long len)
{
    assert(addr>=GALLERY_BASE_TEST && addr-GALLERY_BASE_TEST+len<=sizeof(gallery_flash));
    return gallery_flash+(addr-GALLERY_BASE_TEST);
}
void flash_read_page(unsigned long addr,unsigned long len,uint8_t *out) {memcpy(out,gallery_addr(addr,len),len);}
void flash_write_page(unsigned long addr,unsigned long len,uint8_t *data)
{
    uint8_t *p=gallery_addr(addr,len);
    assert((addr&255u)+len<=256u);
    while (len--) {*p&=*data++;++p;}
}
void flash_erase_sector(unsigned long addr)
{
    assert(!(addr&4095u));memset(gallery_addr(addr,4096u),255,4096u);
}
#endif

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
static battery_reading_t battery={3000,2500,90,3};
const battery_reading_t *battery_get_reading(void) {return &battery;}
uint8_t get_battery_level(uint16_t mv) {return 90;}
uint8_t bowtz_voltage_checkpoint_load(uint32_t *t,uint16_t *mv) {return 0;}
uint8_t bowtz_voltage_checkpoint_store(uint32_t t,uint16_t mv) {return 1;}
static uint8_t board_record[16],board_valid;
uint8_t bowtz_board_record_load(uint8_t config[16]) {if(!board_valid)return 0u;memcpy(config,board_record,16u);return 1u;}
uint8_t bowtz_board_record_store(const uint8_t config[16]) {memcpy(board_record,config,16u);board_valid=1u;return 1u;}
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
static unsigned temp_busy,temp_loads,temp_reads,temp_bits;
int gpio_read(unsigned pin) {
    if (pin==EPD_BUSY && temp_busy) {temp_busy=0;return 1;}
    if (pin==EPD_MOSI) {
        assert(!outputs[pin] && inputs[pin] && levels[EPD_DC] && !levels[EPD_CS]);
        assert(command==0x1b && levels[EPD_CLK] && temp_bits<8);
        return (0x19u & (0x80u>>temp_bits++))!=0;
    }
    return 0;
}
void gpio_write(unsigned pin,unsigned value)
{
    unsigned prev=levels[pin];
    levels[pin]=value;
    if (pin==EPD_RESET && outputs[pin] && !value) ++resets;
    if (pin==EPD_CS && value && !prev && command==0x1b) {
        assert(temp_bits==8 && !outputs[EPD_MOSI]);++temp_reads;command=0;
    }
    if (pin!=EPD_CLK || !value || prev || !outputs[EPD_CLK] || !outputs[EPD_MOSI] ||
        !outputs[EPD_DC] || !outputs[EPD_CS] || levels[EPD_CS]) return;
    shift=(shift<<1)|levels[EPD_MOSI];
    if (++bits!=8) return;
    if (!levels[EPD_DC]) {
        command=shift;
        if (command==0x20 && update==0xb1) {temp_busy=1;++temp_loads;}
        if (command==0x1b) {assert(!temp_busy);temp_bits=0;}
        if (command==0x24) {black_bytes=0;bw_hash=0xffffffffu;}
        if (command==0x20 && update==0xc7) {
            assert(outputs[EPD_MOSI] && !inputs[EPD_MOSI]);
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
static void expect_error(uint8_t op,const uint8_t *data,unsigned n,uint8_t status)
{
    rf_packet_att_write_t req={0};
    req.l2capLen=(uint16_t)(n+6u);req.value=op;req.tail[0]=5u;req.tail[1]=0x10u;
    memcpy(req.tail+2,data,n);reply[0]=0;
    inktag_telink_ble_write(&req);main_loop();
    assert(reply[0]==op && reply[1]==5u && reply[2]==status);
}

static void test_board_adapter(void)
{
    uint8_t selector=2u,write[18]={2u,1u},restore[]={2u,0u};
    ble_connect_callback(0,0,0);my_EPD_BLE_CCC[0]=1;
    request(INKTAG_CMD_GET_IO_CONFIG,&selector,1u);
    assert(reply[3]==1u && reply[4]==2u && inktag_read_u16_le(reply+5)==0x380u);
    memcpy(write+2,reply+7,16u);
    write[8]=13u;
    expect_error(INKTAG_CMD_SET_IO_CONFIG,write,sizeof(write),INKTAG_STATUS_DENIED);
    write[8]=12u;write[13]=28u;write[14]=27u;
    battery.voltage_mv=2500u;
    expect_error(INKTAG_CMD_SET_IO_CONFIG,write,sizeof(write),INKTAG_STATUS_LOW_POWER);
    assert(!board_valid);battery.voltage_mv=3000u;
    request(INKTAG_CMD_SET_IO_CONFIG,write,sizeof(write));
    assert(board_valid && (reply[4]&1u) && !memcmp(reply+23,write+2,16u));
    request(INKTAG_CMD_SET_IO_CONFIG,restore,sizeof(restore));
    assert(reply[4]==2u && !memcmp(reply+7,reply+23,16u));
    ble_disconnect_callback(0,0,0);advance(2u);
    puts("Full App V2 board: readback, forbidden display pin, low voltage, LED save and restore: PASS");
}

#if BOWTZ_GALLERY_STORE_ENABLE
static void test_gallery_adapter(void)
{
    uint8_t desc[40]={INKTAG_TRANSFER_OBJECT_STORED_IMAGE,2,2,1};
    uint8_t chunk[244]={0},retrieve[]={0,0,0,0,0,16};
    uint8_t modes[]={INKTAG_DISPLAY_MODE_SLIDESHOW,30,0,0,0};
    const uint8_t slots=2u;
    uint8_t id,stop=INKTAG_DISPLAY_ACTION_PAUSE;
    memset(gallery_flash,255,sizeof(gallery_flash));
    ble_connect_callback(0,0,0);my_EPD_BLE_CCC[0]=1;
    request(INKTAG_CMD_GET_CAPABILITIES,desc,0);
    assert((inktag_read_u32_le(reply+4)&(INKTAG_CAPABILITY_RESOURCES|INKTAG_CAPABILITY_SLIDESHOW))==0x18u);
    assert(inktag_read_u16_le(reply+18)==8u*slots);
    request(INKTAG_CMD_GET_RESOURCE_INFO,desc,0u);
    assert(inktag_read_u16_le(reply+14)==8u*slots && inktag_read_u16_le(reply+35)==slots);
    assert(inktag_read_u16_le(reply+18)==16u);
    request(INKTAG_CMD_GET_DEVICE_INFO,desc,0u);
    assert(reply[4]==5u && !memcmp(reply+26,"BOWTZ",5u));
    request(INKTAG_CMD_GET_SCREEN_PROFILE,desc,0);
    memcpy(desc+21,reply+3,17);
    inktag_write_u32_le(desc+4,30000u);
    inktag_write_u32_le(desc+12,15000u);inktag_write_u32_le(desc+16,15000u);
    desc[38]=1;desc[39]='A';
    inktag_write_u32_le(desc+8,0u);
    request(INKTAG_CMD_TRANSFER_BEGIN,desc,sizeof(desc));
    request(INKTAG_CMD_TRANSFER_WRITE,chunk,sizeof(chunk));
    ble_disconnect_callback(0,0,0);advance(2u);
    ble_connect_callback(0,0,0);my_EPD_BLE_CCC[0]=1;
    request(INKTAG_CMD_GET_RESOURCE_INFO,desc,0u);
    assert(inktag_read_u16_le(reply+20)==0u);
    for (id=0u;id<slots;++id) {
        uint32_t crc=0xffffffffu;
        memset(chunk+4,id?255:0,240u);
        for(unsigned i=0;i<125;i++) crc=inktag_crc32_update(crc,chunk+4,240u);
        inktag_write_u32_le(desc+8,~crc);
        request(INKTAG_CMD_TRANSFER_BEGIN,desc,sizeof(desc));
        assert(reply[4]==id && inktag_telink_auto_refresh_held());
        for (unsigned i=0;i<125;i++) {
            inktag_write_u32_le(chunk,i*240u);
            request(INKTAG_CMD_TRANSFER_WRITE,chunk,sizeof(chunk));
            assert(inktag_read_u32_le(reply+3)==(i+1u)*240u);
        }
        request(INKTAG_CMD_TRANSFER_COMMIT,chunk,0u);
        assert(reply[3]==id);
    }
    retrieve[0]=(uint8_t)(slots-1u);
    request(INKTAG_CMD_READ_RESOURCE,retrieve,sizeof(retrieve));
    assert(reply[12]==255u);
    unsigned previous=full;
    request(INKTAG_CMD_SET_DISPLAY_MODE,modes,sizeof(modes));
    main_loop();main_loop();
    assert(full==previous+1u);
    assert(inktag_telink_static_display_active());
    ble_disconnect_callback(0,0,0);
    advance(29u);assert(full==previous+1u && (mask & DEEPSLEEP_RETENTION_ADV));
    advance(2u);assert(full==previous+2u);
    ble_connect_callback(0,0,0);my_EPD_BLE_CCC[0]=1;
    request(INKTAG_CMD_DISPLAY_ACTION,&stop,1u);
    ble_disconnect_callback(0,0,0);advance(35u);
    assert(full==previous+2u && inktag_telink_static_display_active());
    puts("Full App V2 gallery: 2 original slots, readback, retention slideshow and stop: PASS");
}
#endif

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
    unsigned samples=temp_loads,reads=temp_reads;
    advance(360);
    assert(temp_loads==samples+6 && temp_reads==reads+12);
    printf("Offline elapsed=%u s, scheduled=%u, C7 on enabled pins=%u, F7=%u, reset pulses=%u\n",
        (unsigned)(get_time()-start-5), (unsigned)(settings.refresh_count-draws),fast-f,full-initial_full,resets-r);
    assert(get_time()==start+365 && settings.refresh_count==draws+6);
    assert(fast==f+6 && full==initial_full && resets==r);
    ble_connect_callback(0,0,0);my_EPD_BLE_CCC[0]=1;
    select_page(start/86400u*86400u+86395u,INKTAG_DISPLAY_MODE_CALENDAR);
    samples=temp_loads;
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
    assert(temp_loads==samples);
    puts("Native BLE clock -> retention -> 6 minutes incl. 29 -> 30 boundary, calendar midnight, static hold: PASS");
    test_board_adapter();
#if BOWTZ_GALLERY_STORE_ENABLE
    test_gallery_adapter();
#endif
}
