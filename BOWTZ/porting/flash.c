#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "drivers.h"
#include "vendor/common/user_config.h"
#include "app_config.h"
#include "drivers/8258/gpio_8258.h"

#include "flash.h"

/* Settings: 0x78000 sector (record at 0x78100).
 * Identity: 0x78120. Voltage checkpoint: 0x78140. Recovery marker: 0x78150.
 * Native dual-bank OTA stages at 0x40000 and is capped at 192 KiB, ending
 * before the WZBZ persistent resource area at 0x70000..0x77fff. The legacy
 * WZBZ staging image is capped at 0x30000 and occupies 0x40000..0x6ffff. */
#define SETTINGS_FLASH_ADDR 0x78100u
#define BLE_IDENTITY_FLASH_ADDR 0x78120u
#define BLE_IDENTITY_RECORD_BYTES 12u
#define VOLTAGE_CHECKPOINT_ADDR 0x78140u
#define RECOVERY_MARKER_ADDR 0x78150u
/* The 16-byte role marker remains outside the Telink OTA bank and voltage record. */
#define RECOVERY_MARKER_BYTES 16u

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

static uint32_t voltage_record_crc(const uint8_t *data)
{
    uint32_t crc=0xffffffffu;uint8_t i,bit;
    for(i=0u;i<12u;++i){crc^=data[i];for(bit=0u;bit<8u;++bit)
        crc=(crc&1u)?(crc>>1)^0xedb88320u:crc>>1;}
    return ~crc;
}

static uint8_t voltage_record_valid(const uint8_t data[16])
{
    uint32_t magic,crc,stamp;uint16_t mv,version;
    memcpy(&magic,data,4u);memcpy(&stamp,data+4u,4u);memcpy(&mv,data+8u,2u);
    memcpy(&version,data+10u,2u);memcpy(&crc,data+12u,4u);
    return (uint8_t)(magic==0x31565742u && version==1u && stamp!=0u &&
        mv>=1800u && mv<=3600u && crc==voltage_record_crc(data));
}

static uint8_t voltage_record_read(uint8_t data[16])
{
    flash_read_page(VOLTAGE_CHECKPOINT_ADDR,16u,data);
    return voltage_record_valid(data);
}

static uint8_t recovery_marker_valid(const uint8_t data[RECOVERY_MARKER_BYTES])
{
    uint32_t magic,crc;uint16_t version,reserved;
    memcpy(&magic,data,4u);memcpy(&version,data+8u,2u);
    memcpy(&reserved,data+10u,2u);memcpy(&crc,data+12u,4u);
    return (uint8_t)(magic==0x31524342u && data[4]==1u && data[5]==0u &&
        data[6]==0u && data[7]==0u && version==1u && reserved==0u &&
        crc==voltage_record_crc(data));
}

static uint8_t recovery_marker_read(uint8_t data[RECOVERY_MARKER_BYTES])
{
    flash_read_page(RECOVERY_MARKER_ADDR,RECOVERY_MARKER_BYTES,data);
    return recovery_marker_valid(data);
}

static void settings_sector_save(const uint8_t *replacement_voltage,
                                 const uint8_t *replacement_recovery)
{
    uint8_t identity[BLE_IDENTITY_RECORD_BYTES],voltage[16],recovery[RECOVERY_MARKER_BYTES];
    uint8_t preserve_identity=ble_identity_read_record(identity);
    uint8_t preserve_voltage=replacement_voltage?1u:voltage_record_read(voltage);
    uint8_t preserve_recovery=replacement_recovery?recovery_marker_valid(replacement_recovery):
        recovery_marker_read(recovery);
    if(replacement_voltage) memcpy(voltage,replacement_voltage,16u);
    if(replacement_recovery) memcpy(recovery,replacement_recovery,RECOVERY_MARKER_BYTES);
    settings.magic=SETTINGS_MAGIC;settings.crc=get_crc();
    flash_erase_sector(SETTINGS_FLASH_ADDR);
    flash_write_page(SETTINGS_FLASH_ADDR,sizeof(settings_struct),(uint8_t *)&settings);
    if(preserve_identity) flash_write_page(BLE_IDENTITY_FLASH_ADDR,BLE_IDENTITY_RECORD_BYTES,identity);
    if(preserve_voltage) flash_write_page(VOLTAGE_CHECKPOINT_ADDR,16u,voltage);
    if(preserve_recovery) flash_write_page(RECOVERY_MARKER_ADDR,RECOVERY_MARKER_BYTES,recovery);
}

void save_settings_to_flash(void)
{
    settings_sector_save(0,0);
}

uint8_t bowtz_voltage_checkpoint_load(uint32_t *sampled_at,uint16_t *voltage_mv)
{
    uint8_t record[16];
    if(!sampled_at || !voltage_mv || !voltage_record_read(record)) return 0u;
    memcpy(sampled_at,record+4u,4u);memcpy(voltage_mv,record+8u,2u);return 1u;
}

uint8_t bowtz_voltage_checkpoint_store(uint32_t sampled_at,uint16_t voltage_mv)
{
    uint8_t record[16];uint32_t magic=0x31565742u,crc,verified_time;uint16_t version=1u,verified_mv;
    if(!sampled_at || voltage_mv<1800u || voltage_mv>3600u) return 0u;
    memset(record,0xff,sizeof(record));memcpy(record,&magic,4u);memcpy(record+4u,&sampled_at,4u);
    memcpy(record+8u,&voltage_mv,2u);memcpy(record+10u,&version,2u);
    crc=voltage_record_crc(record);memcpy(record+12u,&crc,4u);
    if (sampled_at>settings.unix_time) settings.unix_time=sampled_at;
    settings_sector_save(record,0);
    return (uint8_t)(bowtz_voltage_checkpoint_load(&verified_time,&verified_mv) &&
        verified_time==sampled_at && verified_mv==voltage_mv);
}

uint8_t bowtz_ota_recovery_marker_load(void)
{
    uint8_t record[RECOVERY_MARKER_BYTES];
    return recovery_marker_read(record);
}

uint8_t bowtz_ota_recovery_marker_store(uint8_t active)
{
    uint8_t record[RECOVERY_MARKER_BYTES];
    uint32_t magic=0x31524342u,crc,verify_magic,verify_crc;
    uint16_t version=1u,reserved=0u;
    if (!active) {
        memset(record,0xff,sizeof(record));
        settings_sector_save(0,record);
        return (uint8_t)!bowtz_ota_recovery_marker_load();
    }
    memset(record,0,sizeof(record));
    memcpy(record,&magic,4u);record[4]=1u;
    memcpy(record+8u,&version,2u);memcpy(record+10u,&reserved,2u);
    crc=voltage_record_crc(record);memcpy(record+12u,&crc,4u);
    settings_sector_save(0,record);
    if (!recovery_marker_read(record)) return 0u;
    memcpy(&verify_magic,record,4u);memcpy(&verify_crc,record+12u,4u);
    return (uint8_t)(verify_magic==magic && verify_crc==crc);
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
