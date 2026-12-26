#include <stdint.h>
#include "tl_common.h"
#include "app.h"
#include "main.h"
#include "drivers.h"
#include "stack/ble/ble.h"
#include "vendor/common/blt_common.h"

#include "ble.h"
#include "cmd_parser.h"
#include "epd.h"
#include "flash.h"
#include "time.h"
#include "epd_calendar.h"
#include "inktag_diag_config.h"
#include "inktag_telink_ble.h"
#include "bowtz_rgb_led.h"
#include "bowtz_board.h"
#include "battery.h"
#include "inktag_ota_ui.h"
#include "wzbz_compat.h"
#include "wzbz_legacy_ota.h"

#if !BOWTZ_ENABLE_WZBZ_WEBUI
#define wzbz_compat_active() 0u
#endif

RAM uint8_t hour_refresh = 100;
RAM uint8_t minute_refresh = 100;

RAM uint32_t last_draw_unix = 0;
RAM uint8_t first_draw_pending = 1;

extern uint8_t epd_update_state;

#if BOWTZ_DIAG_OFFLINE_AWAKE
static uint8_t app_offline_clock_needs_cpu(void)
{
    return (uint8_t)(!ble_get_connected() && !wzbz_compat_active() &&
        !inktag_telink_auto_refresh_held() && !inktag_telink_static_display_active() &&
        !inktag_telink_device_info_active());
}
#endif

_attribute_ram_code_ void user_init_normal(void)
{
    random_generator_init();
    init_time();
    init_flash();
    bowtz_ota_recovery_init();
    bowtz_board_init();
    bowtz_rgb_led_init();
    battery_init();
    init_ble();
    epd_init();
    inktag_telink_ble_set_recovery_mode(bowtz_ota_recovery_active());
    if (bowtz_ota_recovery_active()) inktag_ota_ui_recovery_start();

    /* 掉电前记录的时间作为起点继续走时 */
    if (settings.unix_time != 0)
        set_time(settings.unix_time);
    (void)battery_poll(get_time());
    ble_update_telemetry();
#if BOWTZ_ENABLE_WZBZ_WEBUI
    wzbz_compat_init();
#endif
}

_attribute_ram_code_ void user_init_deepRetn(void)
{
    blc_ll_initBasicMCU();
    rf_set_power_level_index(RF_POWER_P3p01dBm);
    blc_ll_recoverDeepRetention();
}

_attribute_ram_code_ void main_loop(void)
{
    uint32_t now;
    uint32_t interval_sec;

#if !INKTAG_DIAG_DISABLE_BLE_RUNTIME
    /* Keep the Telink BLE/OTA stack running, but stop normal tag work while
     * the OTA server is receiving Flash pages.  In particular, do not start
     * an EPD refresh or enter low-power mode during an OTA transfer.
     */
#if BOWTZ_DIAG_OFFLINE_AWAKE
    if (app_offline_clock_needs_cpu()) bls_pm_setSuspendMask(SUSPEND_DISABLE);
#endif
    blt_sdk_main_loop();
#if BOWTZ_ENABLE_WZBZ_WEBUI
    wzbz_legacy_ota_process();
    if (wzbz_legacy_ota_active())
    {
        if (epd_update_state) (void)epd_state_handler();
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        return;
    }
#endif
    if (ble_get_ota_started())
    {
        inktag_telink_gallery_quiesce();
        (void)bowtz_ota_recovery_transfer_started();
        /* If OTA starts during an already-running EPD waveform, let that
         * waveform reach its normal BUSY-complete/sleep state.  Do not start
         * any new display work, and never enter suspend while OTA is active.
         */
        (void)inktag_ota_ui_process(1u);
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        return;
    }
    (void)bowtz_ota_recovery_process();
    if (inktag_ota_ui_process(0u)) {
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        return;
    }
    inktag_telink_ble_process();
    if (bowtz_ota_recovery_process()) {
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        return;
    }
#else
    /* Diagnostic only: BLE scheduler and InkTag adapter are paused. */
#endif
    handler_time();

    if (epd_update_state)
    {
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        epd_state_handler();
        return;
    }

    now = get_time();
    if (!inktag_telink_led_output_active() && battery_poll(now))
        ble_update_telemetry();
#if BOWTZ_ENABLE_WZBZ_WEBUI
    wzbz_compat_process(now,ble_get_connected());
#endif
    if (!wzbz_compat_active() && inktag_telink_gallery_process()) {
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        return;
    }
    interval_sec = (settings.refresh_minutes ? settings.refresh_minutes : 1) * 60u;

    /* The hold must guard every source of an automatic redraw, including
     * first_draw_pending and force_refresh_flag. Uploaded frames and CLEAR
     * stay held; built-in pages resume their cadence without a forced redraw.
     */
    if (!wzbz_compat_active() && !inktag_telink_auto_refresh_held() &&
        (first_draw_pending || force_refresh_flag ||
         (!inktag_telink_static_display_active() &&
          (epd_display_voltage_due(now) ||
           (inktag_telink_calendar_active() ?
            (now / 86400u != last_draw_unix / 86400u) :
            (!inktag_telink_device_info_active() &&
             (now / interval_sec != last_draw_unix / interval_sec)))))))
    {
        first_draw_pending = 0;
        force_refresh_flag = 0;
        last_draw_unix = now;
        bls_pm_setSuspendMask(SUSPEND_DISABLE);

        if (inktag_telink_calendar_active())
            epd_calendar_display(now, ble_get_connected(), inktag_telink_week_start());
        else if (inktag_telink_device_info_active())
            epd_display_device_info(now);
        else
            epd_display(now, ble_get_connected(), 0, 0);
        settings.unix_time = now;
        settings.refresh_count++;
        return;
    }

    if (inktag_telink_led_output_active())
    {
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        return;
    }
#if BOWTZ_DIAG_OFFLINE_AWAKE
    if (app_offline_clock_needs_cpu()) {
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        return;
    }
#endif
    blt_pm_proc();
}
