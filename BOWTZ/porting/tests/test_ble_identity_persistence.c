#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "flash.h"

#define FLASH_BYTES 0x80000u
#define SETTINGS_ADDR 0x78100u
#define IDENTITY_ADDR 0x78120u
static uint8_t flash_bytes[FLASH_BYTES];
void flash_read_page(unsigned long addr,unsigned long len,unsigned char *out)
{assert(addr+len<=FLASH_BYTES);memcpy(out,flash_bytes+addr,len);}
void flash_write_page(unsigned long addr,unsigned long len,unsigned char *in)
{unsigned long i;assert(addr+len<=FLASH_BYTES);for(i=0;i<len;++i)flash_bytes[addr+i]&=in[i];}
void flash_erase_sector(unsigned long addr)
{unsigned long start=addr&~4095ul;assert(start+4096u<=FLASH_BYTES);memset(flash_bytes+start,0xff,4096u);}

int main(void)
{
    uint8_t first[6]={0x12,0x34,0x56,0x38,0xc1,0xa4};
    uint8_t second[6]={0x65,0x43,0x21,0x38,0xc1,0xa4};
    uint8_t loaded[6],saved[sizeof(settings_struct)];
    uint32_t saved_time,saved_count;
    unsigned long sector;
    memset(flash_bytes,0xff,sizeof(flash_bytes));
    init_flash();
    assert(!bowtz_ble_identity_load(loaded));
    assert(bowtz_ble_identity_store(first));
    assert(bowtz_ble_identity_load(loaded) && memcmp(first,loaded,6)==0);
    settings.unix_time=123456789u;settings.refresh_count=77u;save_settings_to_flash();
    memset(&settings,0,sizeof(settings));init_flash();
    assert(settings.unix_time==123456789u && settings.refresh_count==77u);
    assert(bowtz_ble_identity_load(loaded) && memcmp(first,loaded,6)==0);
    /* Cold-start OTA initialization erases the complete inactive range. */
    for(sector=0x40000u;sector<0x78000u;sector+=0x1000u)flash_erase_sector(sector);
    assert(bowtz_ble_identity_load(loaded) && memcmp(first,loaded,6)==0);
    /* A torn/corrupt identity record is detected and can be rewritten after
     * erasing settings while retaining the settings struct values. */
    flash_bytes[IDENTITY_ADDR+5u]^=1u;
    assert(!bowtz_ble_identity_load(loaded));
    settings.unix_time=987654321u;settings.refresh_count=88u;
    assert(bowtz_ble_identity_store(second));
    assert(bowtz_ble_identity_load(loaded) && memcmp(second,loaded,6)==0);
    flash_read_page(SETTINGS_ADDR,sizeof(settings_struct),saved);
    memcpy(&saved_time,saved+4u,sizeof(saved_time));
    memcpy(&saved_count,saved+8u,sizeof(saved_count));
    assert(saved_time==987654321u && saved_count==88u);
    assert(!bowtz_ble_identity_store((const uint8_t[]){0,0,0,0x38,0xc1,0xa4}));
    assert(!bowtz_ble_identity_store((const uint8_t[]){0xff,0xff,0xff,0x38,0xc1,0xa4}));
    puts("BLE identity persistence: cold boot, OTA-bank erase isolation, settings-sector preservation, torn-record recovery, MAC validation: PASS");
    return 0;
}
