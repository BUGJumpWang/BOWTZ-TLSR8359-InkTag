#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "drivers.h"
#include "vendor/common/user_config.h"
#include "app_config.h"
#include "drivers/8258/gpio_8258.h"

#include "flash.h"
#include "ota.h"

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
#define BLE_NAME_SUFFIX_ADDR 0x78160u
#define BLE_NAME_SUFFIX_BYTES 16u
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

static uint8_t valid_suffix(const uint8_t *suffix)
{
    unsigned i;
    for(i=0u;i<6u;++i)
        if(!((suffix[i]>='0' && suffix[i]<='9') || (suffix[i]>='A' && suffix[i]<='F'))) return 0u;
    return 1u;
}

static uint8_t ble_name_suffix_record_valid(const uint8_t record[BLE_NAME_SUFFIX_BYTES])
{
    uint8_t n;
    if(record[0]!='B' || record[1]!='N' || record[2]!='M' || !valid_suffix(record+4u)) return 0u;
    if(record[3]!=1u && record[3]!=2u) return 0u;
    n=record[3]==1u?10u:14u;
    return (uint8_t)(ble_identity_crc16(record,n)==(uint16_t)(record[n]|((uint16_t)record[n+1u]<<8)));
}

static uint8_t ble_name_suffix_record_read(uint8_t record[BLE_NAME_SUFFIX_BYTES])
{
    flash_read_page(BLE_NAME_SUFFIX_ADDR,BLE_NAME_SUFFIX_BYTES,record);
    return ble_name_suffix_record_valid(record);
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

uint8_t bowtz_ble_name_suffix_load(uint8_t suffix[6])
{
    uint8_t record[BLE_NAME_SUFFIX_BYTES];
    if(!suffix||!ble_name_suffix_record_read(record))return 0u;
    memcpy(suffix,record+4u,6u);return 1u;
}

void bowtz_ble_resolve_suffix(uint8_t suffix[6],const volatile uint8_t marker[10])
{
    uint8_t record[BLE_NAME_SUFFIX_BYTES],embedded[6];
    uint8_t saved=ble_name_suffix_record_read(record);
    unsigned i;
    for(i=0u;i<6u;++i) embedded[i]=marker[4u+i];
    if(marker[0]!='B' || marker[1]!='N' || marker[2]!='M' || marker[3]!='2' || !valid_suffix(embedded)) {
        if(saved) memcpy(suffix,record+4u,6u);
        return;
    }
    if(saved && record[3]==2u){
        uint32_t size,crc;
        bowtz_ota_running_image(&size,&crc);
        if(size && !memcmp(record+10u,&crc,4u)){
            memcpy(suffix,record+4u,6u);
            return;
        }
    }
    memcpy(suffix,embedded,6u);
}

static void settings_sector_save(const uint8_t *replacement_voltage,const uint8_t *replacement_recovery,const uint8_t *replacement_name);

uint8_t bowtz_ble_name_suffix_store(const uint8_t suffix[6])
{
    uint8_t record[BLE_NAME_SUFFIX_BYTES]={'B','N','M',2u},existing[BLE_NAME_SUFFIX_BYTES];
    uint16_t crc;
    uint32_t size,image_crc;
    if(!suffix || !valid_suffix(suffix)) return 0u;
    bowtz_ota_running_image(&size,&image_crc);
    if(!size) return 0u;
    memcpy(record+4u,suffix,6u);
    memcpy(record+10u,&image_crc,4u);
    crc=ble_identity_crc16(record,14u);
    record[14]=(uint8_t)crc;record[15]=(uint8_t)(crc>>8);
    if(ble_name_suffix_record_read(existing) && !memcmp(existing,record,sizeof(record))) return 1u;
    settings_sector_save(0,0,record);
    return (uint8_t)(ble_name_suffix_record_read(existing) && !memcmp(existing,record,sizeof(record)));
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

/* Pin changes append inside the existing settings sector without erasing it.
 * A normal settings save keeps the newest record and reclaims the entries. */
#define BOARD_JOURNAL_BASE 0x78200u
#define BOARD_ENTRY_BYTES 32u
#define BOARD_ENTRIES 64u
#define BOARD_MAGIC 0x31475042u /* BPG1 */

static uint16_t board_entry_crc(const uint8_t *entry)
{
    return ble_identity_crc16(entry,20u);
}

static uint8_t board_entry_valid(const uint8_t *entry)
{
    uint32_t magic,commit;
    uint16_t crc;
    memcpy(&magic,entry,4u);memcpy(&crc,entry+20u,2u);memcpy(&commit,entry+28u,4u);
    return (uint8_t)(magic==BOARD_MAGIC && commit==0u && entry[4]==1u &&
                     entry[5]==0u && crc==board_entry_crc(entry));
}

static uint8_t board_entry_blank(const uint8_t *entry)
{
    unsigned i;
    for (i=0u;i<BOARD_ENTRY_BYTES;i++) if (entry[i]!=0xffu) return 0u;
    return 1u;
}

static uint8_t board_journal_scan(uint8_t *latest,unsigned *next)
{
    uint8_t entry[BOARD_ENTRY_BYTES];
    unsigned i=BOARD_ENTRIES;
    if (next) *next=0u;
    while (i) {
        --i;
        flash_read_page(BOARD_JOURNAL_BASE+i*BOARD_ENTRY_BYTES,BOARD_ENTRY_BYTES,entry);
        if (board_entry_blank(entry)) continue;
        if (next && !*next) *next=i+1u;
        if (board_entry_valid(entry)) {memcpy(latest,entry,BOARD_ENTRY_BYTES);return 1u;}
    }
    return 0u;
}

uint8_t bowtz_board_record_load(uint8_t config[16])
{
    uint8_t entry[BOARD_ENTRY_BYTES];
    if (!config || !board_journal_scan(entry,0)) return 0u;
    memcpy(config,entry+4u,16u);
    return 1u;
}

uint8_t bowtz_board_record_store(const uint8_t config[16])
{
    uint8_t entry[BOARD_ENTRY_BYTES],verify[BOARD_ENTRY_BYTES],commit[4]={0};
    uint32_t magic=BOARD_MAGIC,addr;
    uint16_t crc;
    unsigned next;
    if (!config || config[0]!=1u || config[1]!=0u) return 0u;
    if (board_journal_scan(verify,&next) && !memcmp(verify+4u,config,16u)) return 1u;
    if (next>=BOARD_ENTRIES) return 0u;
    addr=BOARD_JOURNAL_BASE+next*BOARD_ENTRY_BYTES;
    memset(entry,0xff,sizeof(entry));
    memcpy(entry,&magic,4u);memcpy(entry+4u,config,16u);
    crc=board_entry_crc(entry);memcpy(entry+20u,&crc,2u);
    flash_write_page(addr,22u,entry);
    flash_read_page(addr,BOARD_ENTRY_BYTES,verify);
    if (memcmp(verify,entry,sizeof(entry))) return 0u;
    flash_write_page(addr+28u,4u,commit);
    flash_read_page(addr,BOARD_ENTRY_BYTES,verify);
    return (uint8_t)(board_entry_valid(verify) && !memcmp(verify+4u,config,16u));
}

static void settings_sector_save(const uint8_t *replacement_voltage,
                                 const uint8_t *replacement_recovery,
                                 const uint8_t *replacement_name)
{
    uint8_t identity[BLE_IDENTITY_RECORD_BYTES],voltage[16],recovery[RECOVERY_MARKER_BYTES],name[BLE_NAME_SUFFIX_BYTES];
    uint8_t board[BOARD_ENTRY_BYTES],preserve_board=board_journal_scan(board,0);
    uint8_t preserve_identity=ble_identity_read_record(identity);
    uint8_t preserve_voltage=replacement_voltage?1u:voltage_record_read(voltage);
    uint8_t preserve_recovery=replacement_recovery?recovery_marker_valid(replacement_recovery):
        recovery_marker_read(recovery);
    uint8_t preserve_name=replacement_name?1u:ble_name_suffix_record_read(name);
    if(replacement_voltage) memcpy(voltage,replacement_voltage,16u);
    if(replacement_recovery) memcpy(recovery,replacement_recovery,RECOVERY_MARKER_BYTES);
    if(replacement_name) memcpy(name,replacement_name,BLE_NAME_SUFFIX_BYTES);
    settings.magic=SETTINGS_MAGIC;settings.crc=get_crc();
    flash_erase_sector(SETTINGS_FLASH_ADDR);
    flash_write_page(SETTINGS_FLASH_ADDR,sizeof(settings_struct),(uint8_t *)&settings);
    if(preserve_identity) flash_write_page(BLE_IDENTITY_FLASH_ADDR,BLE_IDENTITY_RECORD_BYTES,identity);
    if(preserve_voltage) flash_write_page(VOLTAGE_CHECKPOINT_ADDR,16u,voltage);
    if(preserve_recovery) flash_write_page(RECOVERY_MARKER_ADDR,RECOVERY_MARKER_BYTES,recovery);
    if(preserve_name) flash_write_page(BLE_NAME_SUFFIX_ADDR,BLE_NAME_SUFFIX_BYTES,name);
    if(preserve_board) flash_write_page(BOARD_JOURNAL_BASE,BOARD_ENTRY_BYTES,board);
}

void save_settings_to_flash(void)
{
    settings_sector_save(0,0,0);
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
    settings_sector_save(record,0,0);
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
        settings_sector_save(0,record,0);
        return (uint8_t)!bowtz_ota_recovery_marker_load();
    }
    memset(record,0,sizeof(record));
    memcpy(record,&magic,4u);record[4]=1u;
    memcpy(record+8u,&version,2u);memcpy(record+10u,&reserved,2u);
    crc=voltage_record_crc(record);memcpy(record+12u,&crc,4u);
    settings_sector_save(0,record,0);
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
