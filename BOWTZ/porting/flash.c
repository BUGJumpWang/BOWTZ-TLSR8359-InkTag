#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "drivers.h"
#include "vendor/common/user_config.h"
#include "app_config.h"
#include "drivers/8258/gpio_8258.h"

#include "flash.h"

/* 设置区固定占用 0x78000 扇区（变量地址 0x78100）。
 * Native OTA 使用 0x00000 / 0x40000 双启动区，备用区上限 224 KiB，
 * 即 0x40000..0x77fff；因此 OTA 擦写不得触及 0x78000 扇区。 */
#define SETTINGS_FLASH_ADDR 0x78100u
#define BLE_IDENTITY_FLASH_ADDR 0x78120u
#define BLE_IDENTITY_RECORD_BYTES 12u

static uint16_t ble_identity_crc16(const uint8_t *data,uint8_t length)
{
    uint16_t crc=0xffffu;
    uint8_t i,bit;
    for(i=0u;i<length;++i) {
        crc^=(uint16_t)data[i]<<8;
        for(bit=0u;bit<8u;++bit) {
            if(crc&0x8000u) crc=(uint16_t)((uint16_t)(crc<<1)^(uint16_t)0x1021u);
            else crc=(uint16_t)(crc<<1);
        }
    }
    return crc;
}

static uint8_t ble_identity_record_valid(const uint8_t record[BLE_IDENTITY_RECORD_BYTES])
{
    uint16_t crc=(uint16_t)(record[10]|((uint16_t)record[11]<<8));
    uint8_t nonzero=(uint8_t)(record[4]|record[5]|record[6]);
    uint8_t not_ff=(uint8_t)(record[4]&record[5]&record[6]);
    return (uint8_t)(record[0]==0x42u && record[1]==0x4fu &&
        record[2]==0x57u && record[3]==0x01u &&
        record[7]==0x38u && record[8]==0xc1u && record[9]==0xa4u &&
        nonzero!=0u && not_ff!=0xffu && ble_identity_crc16(record,10u)==crc);
}

static uint8_t ble_identity_read_record(uint8_t record[BLE_IDENTITY_RECORD_BYTES])
{
    flash_read_page(BLE_IDENTITY_FLASH_ADDR,BLE_IDENTITY_RECORD_BYTES,record);
    return ble_identity_record_valid(record);
}

uint8_t bowtz_ble_identity_load(uint8_t mac[6])
{
    uint8_t record[BLE_IDENTITY_RECORD_BYTES];
    if(!mac || !ble_identity_read_record(record)) return 0u;
    memcpy(mac,record+4u,6u);
    return 1u;
}

uint8_t bowtz_ble_identity_store(const uint8_t mac[6])
{
    uint8_t record[BLE_IDENTITY_RECORD_BYTES],existing[BLE_IDENTITY_RECORD_BYTES],verify[6];
    uint16_t crc;
    if(!mac || mac[3]!=0x38u || mac[4]!=0xc1u || mac[5]!=0xa4u ||
       !(mac[0]|mac[1]|mac[2]) || (uint8_t)(mac[0]&mac[1]&mac[2])==0xffu) return 0u;
    if(ble_identity_read_record(existing))
        return (uint8_t)(memcmp(existing+4u,mac,6u)==0);
    record[0]=0x42u;record[1]=0x4fu;record[2]=0x57u;record[3]=0x01u;
    memcpy(record+4u,mac,6u);crc=ble_identity_crc16(record,10u);
    record[10]=(uint8_t)crc;record[11]=(uint8_t)(crc>>8);
    /* Re-erase only the settings sector, preserving valid settings and any
     * valid old identity. Invalid/torn records are cleared before rewrite. */
    save_settings_to_flash();
    flash_write_page(BLE_IDENTITY_FLASH_ADDR,BLE_IDENTITY_RECORD_BYTES,record);
    return (uint8_t)(bowtz_ble_identity_load(verify) && memcmp(verify,mac,6u)==0);
}

RAM settings_struct settings;

uint32_t get_crc(void)
{
    uint32_t crc = 0x5Au;
    int i;
    for (i = 0; i < (int)(sizeof(settings_struct) - sizeof(uint32_t)); i++)
    {
        crc = ((crc << 1) | (crc >> 31)) ^ ((uint8_t *)&settings)[i];
    }
    return crc;
}

void reset_settings_to_default(void)
{
    settings.magic = SETTINGS_MAGIC;
    settings.unix_time = 0;
    settings.refresh_count = 0;
    settings.refresh_minutes = 1;
    settings.crc = 0;
}

void save_settings_to_flash(void)
{
    uint8_t identity[BLE_IDENTITY_RECORD_BYTES];
    uint8_t preserve_identity=ble_identity_read_record(identity);
    settings.magic = SETTINGS_MAGIC;
    settings.crc = get_crc();
    flash_erase_sector(SETTINGS_FLASH_ADDR);
    flash_write_page(SETTINGS_FLASH_ADDR, sizeof(settings_struct), (uint8_t *)&settings);
    if(preserve_identity)
        flash_write_page(BLE_IDENTITY_FLASH_ADDR,BLE_IDENTITY_RECORD_BYTES,identity);
}

void init_flash(void)
{
    flash_read_page(SETTINGS_FLASH_ADDR, sizeof(settings), (uint8_t *)&settings);

    if ((settings.magic != SETTINGS_MAGIC) || (settings.crc != get_crc()) || (settings.refresh_minutes == 0))
    {
        reset_settings_to_default();
        save_settings_to_flash();
    }
}
