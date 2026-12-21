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
#include "battery.h"

RAM uint8_t hour_refresh = 100;
RAM uint8_t minute_refresh = 100;

RAM uint32_t last_draw_unix = 0;
RAM uint8_t first_draw_pending = 1;

extern uint8_t epd_update_state;

_attribute_ram_code_ void user_init_normal(void)
{
    random_generator_init();
    init_time();
    init_flash();
    bowtz_rgb_led_init();
    battery_init();
    init_ble();
    epd_init();

    /* 掉电前记录的时间作为起点继续走时 */
    if (settings.unix_time != 0)
        set_time(settings.unix_time);
    (void)battery_poll(get_time());
    ble_update_telemetry();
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
    blt_sdk_main_loop();
    if (ble_get_ota_started())
    {
        /* If OTA starts during an already-running EPD waveform, let that
         * waveform reach its normal BUSY-complete/sleep state.  Do not start
         * any new display work, and never enter suspend while OTA is active.
         */
        if (epd_update_state)
            epd_state_handler();
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        return;
    }
    inktag_telink_ble_process();
#else
    /* Diagnostic only: BLE scheduler and InkTag adapter are paused. */
#endif
    handler_time();

    if (epd_update_state)
    {
        /* 刷新进行中：保持唤醒，借 EPD_BUSY 引脚唤醒尽快收尾并休眠 */
        epd_state_handler();
        cpu_set_gpio_wakeup(EPD_BUSY, 1, 1);
        bls_pm_setWakeupSource(PM_WAKEUP_PAD);
        bls_pm_setSuspendMask(SUSPEND_DISABLE);
        return;
    }

    now = get_time();
    if (!inktag_telink_led_output_active() && battery_poll(now)) {
        ble_update_telemetry();
        if (inktag_telink_calendar_active() && !inktag_telink_auto_refresh_held())
            force_refresh_flag = 1u;
    }
    interval_sec = (settings.refresh_minutes ? settings.refresh_minutes : 1) * 60u;

    /* The hold must guard every source of an automatic redraw, including
     * first_draw_pending and force_refresh_flag. Static pages keep their
     * hold across BLE disconnect/retention; a selected CLOCK/CALENDAR page
     * resumes its cadence without a connection-triggered redraw.
     */
    if (!inktag_telink_auto_refresh_held() &&
        (first_draw_pending || force_refresh_flag ||
         (!inktag_telink_static_display_active() &&
          (inktag_telink_calendar_active() ?
           (now / 86400u != last_draw_unix / 86400u) :
           (now / interval_sec != last_draw_unix / interval_sec)))))
    {
        first_draw_pending = 0;
        force_refresh_flag = 0;
        last_draw_unix = now;

        if (inktag_telink_calendar_active())
            epd_calendar_display(now, ble_get_connected(), inktag_telink_week_start());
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
    blt_pm_proc();
}
