#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "drivers/8258/pm.h"
#include "stack/ble/ble.h"
#include "stack/ble/service/ble_ll_ota.h"
#include "ota.h"
#include "ble.h"
#include "inktag_ota_ui.h"
#include "inktag_protocol_core.h"

/*
 * BOWTZ 4.2 inch / TLSR8359F512ET32 native Telink dual-bank OTA map.
 *
 * Active bank: 0x00000
 * Alternate boot bank: 0x40000
 * OTA limit: 192 KiB (0x30000 bytes), so the OTA erase/write range is
 *            0x40000..0x6ffff. WZBZ persistent resources use 0x70000..0x77fff.
 * Settings: 0x78000 sector (SETTINGS_FLASH_ADDR=0x78100) is preserved.
 *
 * The previous page-copy updater could brick the tag on power loss and is
 * intentionally removed from the active build. WZBZ's compatibility APPLY path is
 * separate and deliberately copies from staging to the active 0x00000 image.
 * Telink's closed BLE stack OTA server now
 * owns packet sequencing, CRC checking, inactive-bank writes, and boot flip.
 */
#define BOWTZ_OTA_ALT_BOOT_ADDR   0x40000
#define BOWTZ_OTA_TIMEOUT_US      180000000u
#define RECOVERY_REBOOT_DELAY_MS  800u

extern uint8_t ota_started;
static RAM uint8_t m_recovery_active,m_recovery_persisted;
static RAM uint8_t m_recovery_transfer_marker_cleared,m_recovery_restore_pending;
static RAM uint8_t m_recovery_reboot_pending;
static RAM uint32_t m_recovery_reboot_deadline,m_recovery_restore_retry_at;
static RAM uint32_t m_stage_verify_total,m_stage_verify_size,m_stage_verify_pos;
static RAM uint32_t m_stage_verify_crc,m_stage_verify_stored;
static RAM uint8_t m_stage_verify_active,m_stage_verify_result;

_attribute_ram_code_ void bowtz_ota_start_callback(void)
{
    ota_started = 1;
    if (m_recovery_active) inktag_ota_ui_recovery_start();
    else inktag_ota_ui_begin();
    /* Hold the MCU awake and request a short connection interval during OTA. */
    bls_pm_setSuspendMask(SUSPEND_DISABLE);
    ble_set_connection_speed(6);
}

_attribute_ram_code_ void bowtz_ota_result_callback(int result)
{
    /* The SDK owns protocol result reporting and reboot. On an error, let the
     * normal application loop resume after the SDK has left OTA mode. On
     * success keep the app quiescent until the SDK reboots into the new bank.
     * No Flash I/O belongs in this callback.
     */
    if (result != OTA_SUCCESS) {
        ota_started = 0;
        if (m_recovery_active && m_recovery_transfer_marker_cleared)
            m_recovery_restore_pending=1u;
        inktag_ota_ui_result(result);
    }
}

void bowtz_ota_recovery_init(void)
{
    m_recovery_active=bowtz_ota_recovery_marker_load();
    m_recovery_persisted=m_recovery_active;
    m_recovery_transfer_marker_cleared=0u;
    m_recovery_restore_pending=0u;
    m_recovery_reboot_pending=0u;
}

uint8_t bowtz_ota_recovery_active(void)
{
    return m_recovery_active;
}

uint8_t bowtz_ota_recovery_enter(void)
{
    if (m_recovery_active && m_recovery_persisted) return 1u;
    if (!bowtz_ota_recovery_marker_store(1u)) return 0u;
    m_recovery_active=1u;
    m_recovery_persisted=1u;
    m_recovery_transfer_marker_cleared=0u;
    m_recovery_restore_pending=0u;
    return 1u;
}

uint8_t bowtz_ota_recovery_cancel_entry(void)
{
    if (!m_recovery_active) return 1u;
    if (!bowtz_ota_recovery_marker_store(0u)) return 0u;
    m_recovery_active=0u;
    m_recovery_persisted=0u;
    m_recovery_transfer_marker_cleared=0u;
    m_recovery_restore_pending=0u;
    m_recovery_reboot_pending=0u;
    m_recovery_reboot_deadline=0u;
    return 1u;
}

uint8_t bowtz_ota_recovery_schedule_reboot(void)
{
    if (!m_recovery_active || !m_recovery_persisted || m_recovery_reboot_pending)
        return 0u;
    m_recovery_reboot_deadline=0u;
    m_recovery_reboot_pending=1u;
    return 1u;
}

uint8_t bowtz_ota_recovery_transfer_started(void)
{
    if (!m_recovery_active || !m_recovery_persisted || m_recovery_transfer_marker_cleared)
        return 1u;
    if (!bowtz_ota_recovery_marker_store(0u)) return 0u;
    m_recovery_persisted=0u;
    m_recovery_transfer_marker_cleared=1u;
    return 1u;
}

uint8_t bowtz_ota_recovery_process(void)
{
    if (m_recovery_restore_pending &&
        (int32_t)(clock_time()-m_recovery_restore_retry_at)>=0) {
        if (bowtz_ota_recovery_marker_store(1u)) {
            m_recovery_persisted=1u;
            m_recovery_transfer_marker_cleared=0u;
            m_recovery_restore_pending=0u;
        } else {
            m_recovery_restore_retry_at=clock_time()+
                CLOCK_16M_SYS_TIMER_CLK_1S;
        }
    }
    if (m_recovery_reboot_pending && !epd_update_state) {
        if (!m_recovery_reboot_deadline) {
            m_recovery_reboot_deadline=clock_time()+
                RECOVERY_REBOOT_DELAY_MS*CLOCK_16M_SYS_TIMER_CLK_1MS;
            return 0u;
        }
        if ((int32_t)(clock_time()-m_recovery_reboot_deadline)>=0) {
            m_recovery_reboot_pending=0u;
            start_reboot();
            return 1u;
        }
    }
    return 0u;
}

static uint32_t ota_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) |
           ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}

/* The SDK keeps the first magic byte erased until it commits the bank.
 * Validate the exact shipped BIN, including its independent CRC32 trailer. */
static uint8_t ota_check_image(uint32_t base,uint8_t staged,uint32_t expected_total,
                               uint32_t *size,uint32_t *checksum)
{
    static RAM uint8_t buf[256];
    uint32_t pos,len,crc=0xffffffffu,stored;
    flash_read_page(base,32u,buf);
    if (buf[8]!=(staged?0xffu:'K') || buf[9]!='N' || buf[10]!='L' || buf[11]!='T') return 0u;
    len=ota_le32(buf+0x18u);
    if (len<32u || len>BOWTZ_OTA_MAX_FW_SIZE_K*1024u-4u || (len&3u) ||
        (expected_total && len+4u!=expected_total)) return 0u;
    flash_read_page(base+len,4u,buf);
    stored=((uint32_t)buf[0]<<24)|((uint32_t)buf[1]<<16)|((uint32_t)buf[2]<<8)|buf[3];
    for (pos=0u;pos<len;) {
        uint16_t n=(uint16_t)(len-pos>=sizeof(buf)?sizeof(buf):len-pos);
        flash_read_page(base+pos,n,buf);
        if (staged && !pos) buf[8]='K';
        crc=inktag_crc32_update(crc,buf,n);
        pos+=n;
    }
    if (~crc!=stored) return 0u;
    if (size) *size=len;
    if (checksum) *checksum=stored;
    return 1u;
}

uint8_t bowtz_ota_staged_image_valid(uint32_t total)
{
    uint32_t target=ota_program_offset;
    return (uint8_t)(total && (target==0u || target==BOWTZ_OTA_ALT_BOOT_ADDR) &&
        ota_check_image(target,1u,total,0,0));
}

uint8_t bowtz_ota_staged_verify_begin(uint32_t total)
{
    uint8_t header[32],trailer[4];
    uint32_t base=ota_program_offset,len;
    if (!total || total>BOWTZ_OTA_MAX_FW_SIZE_K*1024u ||
        (base!=0u && base!=BOWTZ_OTA_ALT_BOOT_ADDR)) return 0u;
    flash_read_page(base,32u,header);
    if (header[8]!=0xffu || header[9]!='N' || header[10]!='L' || header[11]!='T') return 0u;
    len=ota_le32(header+0x18u);
    if (len<32u || len>BOWTZ_OTA_MAX_FW_SIZE_K*1024u-4u || (len&3u) || len+4u!=total) return 0u;
    flash_read_page(base+len,4u,trailer);
    m_stage_verify_total=total;
    m_stage_verify_size=len;
    m_stage_verify_pos=0u;
    m_stage_verify_crc=0xffffffffu;
    m_stage_verify_stored=((uint32_t)trailer[0]<<24)|((uint32_t)trailer[1]<<16)|
                          ((uint32_t)trailer[2]<<8)|trailer[3];
    m_stage_verify_active=1u;
    m_stage_verify_result=0u;
    return 1u;
}

uint8_t bowtz_ota_staged_verify_step(uint32_t *verified,uint32_t *total)
{
    static RAM uint8_t buf[256];
    uint16_t n;
    uint8_t result;
    if (total) *total=m_stage_verify_total;
    if (!m_stage_verify_active) {
        if (verified) *verified=m_stage_verify_result==1u?m_stage_verify_total:m_stage_verify_pos;
        return m_stage_verify_result;
    }
    n=(uint16_t)(m_stage_verify_size-m_stage_verify_pos>=sizeof(buf)?sizeof(buf):
                 m_stage_verify_size-m_stage_verify_pos);
    flash_read_page(ota_program_offset+m_stage_verify_pos,n,buf);
    if (!m_stage_verify_pos) buf[8]='K';
    m_stage_verify_crc=inktag_crc32_update(m_stage_verify_crc,buf,n);
    m_stage_verify_pos+=n;
    result=0u;
    if (m_stage_verify_pos>=m_stage_verify_size) {
        m_stage_verify_active=0u;
        m_stage_verify_result=(uint8_t)(~m_stage_verify_crc==m_stage_verify_stored?1u:2u);
        result=m_stage_verify_result;
    }
    if (verified) *verified=result==1u?m_stage_verify_total:m_stage_verify_pos;
    return result;
}

void bowtz_ota_running_image(uint32_t *size,uint32_t *checksum)
{
    static RAM uint32_t cached_size,cached_crc;
    static RAM uint8_t checked;
    uint32_t target=ota_program_offset;
    if (!checked && (target==0u || target==BOWTZ_OTA_ALT_BOOT_ADDR)) {
        (void)ota_check_image(target^BOWTZ_OTA_ALT_BOOT_ADDR,0u,0u,&cached_size,&cached_crc);
        checked=1u;
    }
    *size=cached_size;
    *checksum=cached_crc;
}

void bowtz_ota_configure_early(void)
{
    /* Must run before BLE/system initialization. Size is in KiB and 4-KiB aligned. */
    bls_ota_set_fwSize_and_fwBootAddr(BOWTZ_OTA_MAX_FW_SIZE_K, BOWTZ_OTA_ALT_BOOT_ADDR);
}

void bowtz_ota_init(void)
{
    /* Called only on a normal cold boot, after early Flash/boot-map setup.
     * SDK erases only the inactive OTA bank selected by ota_program_offset.
     */
    bls_ota_clearNewFwDataArea();
    bls_ota_setTimeout(BOWTZ_OTA_TIMEOUT_US);
    bls_ota_registerStartCmdCb(bowtz_ota_start_callback);
    bls_ota_registerResultIndicateCb(bowtz_ota_result_callback);
}
