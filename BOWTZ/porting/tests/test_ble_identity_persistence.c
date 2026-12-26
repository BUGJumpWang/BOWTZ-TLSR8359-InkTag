#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "flash.h"
#include "ble.h"
#define RAM
#define BLE_SUCCESS 0
static uint32_t image_crc=0x11112222u;
static uint8_t bowtz_ble_name_suffix_marker[10],mac_public[6],radio[28],recovery,radio_failure;
void bowtz_ota_running_image(uint32_t *size,uint32_t *crc){*size=100u;*crc=image_crc;}
static uint8_t bowtz_ota_recovery_active(void){return recovery;}
static int bls_ll_setAdvData(uint8_t *data,uint8_t n){
    if(radio_failure)return 1;
    assert(n==24u || n==28u);memcpy(radio,data,n);return 0;
}
#include "ble_name.inc"

static void check_name(const char *expected){
    unsigned n=(unsigned)strlen(expected);
    assert(n==inktag_device_name_length && !strcmp((const char *)inktag_device_name_plain,expected));
    assert(ble_name[0]==n+1u && !memcmp(ble_name+2,expected,n));
    assert(advertising_data[3]==n+1u && !memcmp(advertising_data+5,expected,n));
    assert(!memcmp(advertising_data+5+n,(const uint8_t[]){5,255,247,4,2,3},6));
}

#define FLASH_BYTES 0x80000u
#define SETTINGS_ADDR 0x78100u
#define IDENTITY_ADDR 0x78120u
#define VOLTAGE_ADDR 0x78140u
#define NAME_ADDR 0x78160u
static uint8_t flash_bytes[FLASH_BYTES],drop_voltage_write,drop_board_commit;
static unsigned erase_count;
void flash_read_page(unsigned long addr,unsigned long len,unsigned char *out)
{assert(addr+len<=FLASH_BYTES);memcpy(out,flash_bytes+addr,len);}
void flash_write_page(unsigned long addr,unsigned long len,unsigned char *in)
{unsigned long i;assert(addr+len<=FLASH_BYTES);if(addr==VOLTAGE_ADDR && drop_voltage_write)return;if(drop_board_commit && addr>=0x78200u && addr<0x78a00u && (addr&31u)==28u)return;for(i=0;i<len;++i)flash_bytes[addr+i]&=in[i];}
void flash_erase_sector(unsigned long addr)
{unsigned long start=addr&~4095ul;assert(start+4096u<=FLASH_BYTES);++erase_count;memset(flash_bytes+start,0xff,4096u);}

int main(int argc,char **argv)
{
    uint8_t first[6]={0x12,0x34,0x56,0x38,0xc1,0xa4};
    uint8_t second[6]={0x65,0x43,0x21,0x38,0xc1,0xa4};
    uint8_t loaded[6],suffix[6],saved[sizeof(settings_struct)];
    uint32_t saved_time,saved_count,voltage_time;uint16_t voltage_mv;
    unsigned long sector;
    uint8_t pins[16]={1},prev[16],loaded_pins[16];
    unsigned before_erase,i;
    memset(flash_bytes,0xff,sizeof(flash_bytes));
    init_flash();
    assert(!bowtz_ble_identity_load(loaded));
    assert(bowtz_ble_identity_store(first));
    assert(bowtz_ble_identity_load(loaded) && memcmp(first,loaded,6)==0);
    assert(argc==2 && strlen(argv[1])==10);
    memcpy(mac_public,first,6);
    memcpy(bowtz_ble_name_suffix_marker,"BNM2------",10);
    start_name();check_name("IKT_TL_563412");
    memcpy(flash_bytes+NAME_ADDR,(const uint8_t[]){'B','N','M',1,'5','3','8','0','0','0',0x2a,0xa8},12);
    start_name();check_name("IKT_TL_538000");
    memcpy(bowtz_ble_name_suffix_marker,argv[1],10);
    start_name();check_name("IKT_TL_A1B2C3");
    assert(bowtz_ble_name_suffix_load(suffix) && !memcmp(suffix,"538000",6));
    assert(bowtz_ble_name_suffix_store((const uint8_t *)"00FA33"));
    assert(bowtz_ble_apply_suffix((const uint8_t *)"00FA33"));check_name("IKT_TL_00FA33");
    assert(!memcmp(radio,advertising_data,24));
    radio_failure=1;assert(!bowtz_ble_apply_suffix((const uint8_t *)"F0BEEF"));check_name("IKT_TL_00FA33");radio_failure=0;
    save_settings_to_flash();init_flash();start_name();check_name("IKT_TL_00FA33");
    ++image_crc;memcpy(bowtz_ble_name_suffix_marker,"BNM2000000",10);
    start_name();check_name("IKT_TL_000000");
    memcpy(bowtz_ble_name_suffix_marker,"BNM2D4E5F6",10);
    recovery=1;start_name();check_name("IKT_TL_D4E5F6_OTA");
    assert(bowtz_ble_apply_suffix((const uint8_t *)"123ABC"));check_name("IKT_TL_123ABC_OTA");
    assert(!memcmp(radio,advertising_data,28));
    recovery=0;start_name();check_name("IKT_TL_D4E5F6");
    assert(!memcmp(first,mac_public,6));
    flash_bytes[NAME_ADDR+10u]^=1u;
    assert(!bowtz_ble_name_suffix_load(suffix));
    start_name();check_name("IKT_TL_D4E5F6");
    assert(!bowtz_ota_recovery_marker_load());
    assert(bowtz_ota_recovery_marker_store(1u) && bowtz_ota_recovery_marker_load());
    assert(bowtz_voltage_checkpoint_store(1800000000u,3200u));
    assert(bowtz_voltage_checkpoint_load(&voltage_time,&voltage_mv));
    assert(voltage_time==1800000000u && voltage_mv==3200u);
    settings.unix_time=123456789u;settings.refresh_count=77u;save_settings_to_flash();
    memset(&settings,0,sizeof(settings));init_flash();
    assert(settings.unix_time==123456789u && settings.refresh_count==77u);
    assert(bowtz_ble_identity_load(loaded) && memcmp(first,loaded,6)==0);
    assert(bowtz_ble_name_suffix_store((const uint8_t *)"A1B2C3"));
    assert(bowtz_ble_name_suffix_load(suffix) && memcmp(suffix,"A1B2C3",6)==0);
    assert(!bowtz_ble_name_suffix_store((const uint8_t *)"A1B2CG"));
    assert(bowtz_voltage_checkpoint_load(&voltage_time,&voltage_mv));
    assert(voltage_time==1800000000u && voltage_mv==3200u);
    assert(bowtz_voltage_checkpoint_store(1800604800u,3210u));
    assert(bowtz_voltage_checkpoint_load(&voltage_time,&voltage_mv));
    assert(voltage_time==1800604800u && voltage_mv==3210u);
    memset(&settings,0,sizeof(settings));init_flash();
    assert(settings.unix_time==voltage_time && settings.refresh_count==77u);
    drop_voltage_write=1u;
    assert(!bowtz_voltage_checkpoint_store(1801209600u,3210u));
    assert(!bowtz_voltage_checkpoint_load(&voltage_time,&voltage_mv));
    drop_voltage_write=0u;
    assert(bowtz_voltage_checkpoint_store(1801209600u,3210u));
    /* Cold-start OTA initialization erases the complete inactive range,
     * preserving the recovery marker and voltage checkpoint. */
    for(sector=0x40000u;sector<0x78000u;sector+=0x1000u)flash_erase_sector(sector);
    assert(bowtz_ble_identity_load(loaded) && memcmp(first,loaded,6)==0);
    assert(bowtz_ble_name_suffix_load(suffix) && memcmp(suffix,"A1B2C3",6)==0);
    assert(bowtz_ota_recovery_marker_load());
    assert(bowtz_ota_recovery_marker_store(0u) && !bowtz_ota_recovery_marker_load());
    assert(bowtz_ota_recovery_marker_store(1u) && bowtz_ota_recovery_marker_load());
    /* A torn/corrupt identity record is detected and can be rewritten after
     * erasing settings while retaining the settings struct values. */
    flash_bytes[IDENTITY_ADDR+5u]^=1u;
    assert(!bowtz_ble_identity_load(loaded));
    settings.unix_time=987654321u;settings.refresh_count=88u;
    assert(bowtz_ble_identity_store(second));
    assert(bowtz_ble_identity_load(loaded) && memcmp(second,loaded,6)==0);
    assert(bowtz_ota_recovery_marker_load());
    flash_read_page(SETTINGS_ADDR,sizeof(settings_struct),saved);
    memcpy(&saved_time,saved+4u,sizeof(saved_time));
    memcpy(&saved_count,saved+8u,sizeof(saved_count));
    assert(saved_time==987654321u && saved_count==88u);
    assert(!bowtz_ble_identity_store((const uint8_t[]){0,0,0,0x38,0xc1,0xa4}));
    assert(!bowtz_ble_identity_store((const uint8_t[]){0xff,0xff,0xff,0x38,0xc1,0xa4}));
    assert(NAME_ADDR==0x78160u);
    assert(!bowtz_board_record_load(loaded_pins));
    before_erase=erase_count;
    pins[11]=27u;assert(bowtz_board_record_store(pins));
    assert(bowtz_board_record_load(loaded_pins) && !memcmp(loaded_pins,pins,sizeof(pins)));
    memcpy(prev,pins,sizeof(pins));pins[11]=28u;
    drop_board_commit=1u;assert(!bowtz_board_record_store(pins));drop_board_commit=0u;
    assert(bowtz_board_record_load(loaded_pins) && !memcmp(loaded_pins,prev,sizeof(pins)));
    for (i=2u;i<64u;i++) {pins[11]=(uint8_t)i;assert(bowtz_board_record_store(pins));}
    assert(bowtz_board_record_store(pins));
    prev[11]=64u;assert(!bowtz_board_record_store(prev));
    assert(erase_count==before_erase);
    save_settings_to_flash();init_flash();
    assert(bowtz_board_record_load(loaded_pins) && !memcmp(loaded_pins,pins,sizeof(pins)));
    assert(bowtz_board_record_store(prev));
    assert(bowtz_ble_identity_load(loaded) && !memcmp(second,loaded,6));
    assert(bowtz_ota_recovery_marker_load());
    assert(bowtz_voltage_checkpoint_load(&voltage_time,&voltage_mv) && voltage_mv==3210u);
    puts("Board pin journal: append/readback, torn commit, full journal, settings compaction, identity isolation: PASS");
    puts("BLE identity/recovery/name persistence: cold boot, OTA-bank erase isolation, settings-sector preservation, torn-record recovery, MAC and suffix validation: PASS");
    return 0;
}
