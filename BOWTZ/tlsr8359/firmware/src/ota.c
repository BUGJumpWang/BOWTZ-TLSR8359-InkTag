#include <stdint.h>
#include "tl_common.h"
#include "stack/ble/ble.h"
#include "stack/ble/service/ble_ll_ota.h"
#include "ota.h"
#include "ble.h"

/*
 * BOWTZ 4.2 inch / TLSR8359F512ET32 native Telink dual-bank OTA map.
 *
 * Active bank: 0x00000
 * Alternate boot bank: 0x40000
 * OTA limit: 224 KiB (0x38000 bytes), so the OTA erase/write range is
 *            0x40000..0x77fff.
 * Settings: 0x78000 sector (SETTINGS_FLASH_ADDR=0x78100) is preserved.
 *
 * The previous page-copy updater could brick the tag on power loss and is
 * intentionally removed from the active build. Telink's closed BLE stack OTA server now
 * owns packet sequencing, CRC checking, inactive-bank writes, and boot flip.
 */
#define BOWTZ_OTA_MAX_FW_SIZE_K   224
#define BOWTZ_OTA_ALT_BOOT_ADDR   0x40000
#define BOWTZ_OTA_TIMEOUT_US      180000000u

extern uint8_t ota_started;

_attribute_ram_code_ void bowtz_ota_start_callback(void)
{
    ota_started = 1;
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
    if (result != OTA_SUCCESS)
        ota_started = 0;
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
