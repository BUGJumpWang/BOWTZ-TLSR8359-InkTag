#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "epd.h"
#include "epd_spi.h"
#include "reference_ui.h"
#include "drivers.h"
#include "stack/ble/ble.h"
#include "flash.h"

#define EPD_FRAME_CLOCK 0u
#define EPD_FRAME_CALENDAR 1u
#define EPD_FRAME_OTA 2u
#define EPD_FRAME_DEVICE_INFO 3u
#define EPD_FW_VERSION (((uint32_t)FW_VERSION_MAJOR<<16)|((uint32_t)FW_VERSION_MINOR<<8)|FW_VERSION_PATCH)

extern uint8_t mac_public[6];
uint8_t epd_buffer[EPD_PLANE_SIZE];
RAM uint8_t epd_update_state=0u;
static RAM uint8_t m_frame_valid=0u;
static RAM uint8_t m_frame_page=EPD_FRAME_CLOCK;
static RAM uint8_t m_frame_week_start=1u;
static RAM uint8_t m_partial_count=0u;
static RAM uint8_t m_partial_pending=0u;
#if BOWTZ_CLOCK_PARTIAL_REFRESH
static RAM uint32_t m_clock_partial_started;
#define CLOCK_FAST_SETTLE_MS 200u
#endif
static RAM uint8_t m_ota_percent=0u;
static RAM uint8_t m_ota_total_known=0u;
static RAM uint8_t m_ota_failed=0u;
static RAM uint8_t m_ota_recovery_mode=0u;
static RAM uint32_t m_frame_unix=0u;
static RAM uint32_t m_clock_last_full_unix=0u;
static RAM uint8_t m_clock_last_full_valid=0u;
static RAM uint32_t m_frame_generation=0u;
static RAM uint32_t m_ota_received=0u;
static RAM uint32_t m_ota_total=0u;
static RAM const char *m_ota_message=0;
static RAM battery_reading_t m_frame_reading;
static RAM uint8_t m_voltage_checkpoint_valid=0u;
static RAM uint32_t m_voltage_checkpoint_time=0u,m_voltage_store_attempt=0u;
static RAM uint16_t m_voltage_checkpoint_mv=0u;
static RAM int16_t m_panel_temperature_c=EPD_TEMP_UNKNOWN;
#define VOLTAGE_CHECK_INTERVAL_SECONDS (7u*24u*60u*60u)

void epd_buffer_clear(void)
{
    memset(epd_buffer,0,EPD_PLANE_SIZE);
}

void epd_pixel(int16_t x,int16_t y)
{
    if (x<0 || y<0 || x>=EPD_WIDTH || y>=EPD_HEIGHT) return;
    epd_buffer[(int32_t)y*EPD_LINE_BYTES+(x>>3)]|=(uint8_t)(0x80u>>(x&7));
}

void epd_init(void)
{
    epd_buffer_clear();
    m_ota_recovery_mode=0u;
    m_panel_temperature_c=EPD_TEMP_UNKNOWN;
    m_voltage_checkpoint_valid=bowtz_voltage_checkpoint_load(&m_voltage_checkpoint_time,&m_voltage_checkpoint_mv);
    m_voltage_store_attempt=0u;
    epd_update_state=0u;
    m_frame_valid=0u;
    m_partial_count=0u;
    m_partial_pending=0u;
}

void epd_invalidate_reference_frame(void)
{
    m_frame_valid=0u;
}

static void epd_render_frame(uint8_t plane,uint8_t page,uint32_t unix_time,
                             const battery_reading_t *reading,uint8_t week_start,
                             uint8_t ota_percent,uint32_t ota_received,
                             uint32_t ota_total,uint8_t ota_total_known,
                             uint8_t ota_failed)
{
    epd_buffer_clear();
    if (page==EPD_FRAME_OTA) {
        if (plane) {
            epd_buffer_clear();
            return;
        }
        if (m_ota_message)
            ref_ui_ota_frame_text(plane,ota_percent,ota_received,ota_total,
                                  ota_total_known,m_ota_message,reading);
        else if (m_ota_recovery_mode)
            ref_ui_recovery_frame(plane,ota_percent,ota_received,ota_total,
                                  ota_total_known,ota_failed,reading);
        else
            ref_ui_ota_frame(plane,ota_percent,ota_received,ota_total,
                             ota_total_known,ota_failed,reading);
        return;
    }
    if (page==EPD_FRAME_CLOCK) {
        ref_ui_clock_frame(plane,unix_time,reading);
        if (!plane) ref_ui_clock_digits(unix_time);
        return;
    }
    if (page==EPD_FRAME_DEVICE_INFO) {
        ref_ui_device_info_frame(plane,reading,mac_public,EPD_FW_VERSION);
        return;
    }
    ref_ui_frame(plane,unix_time,reading);
    ref_ui_calendar_plane(plane,unix_time,week_start);
}

static void epd_write_full_frame(uint8_t page,uint32_t unix_time,
                                 const battery_reading_t *reading,uint8_t week_start,
                                 uint8_t ota_percent,uint32_t ota_received,
                                 uint32_t ota_total,uint8_t ota_total_known,
                                 uint8_t ota_failed)
{
    epd_render_frame(0u,page,unix_time,reading,week_start,ota_percent,
                     ota_received,ota_total,ota_total_known,ota_failed);
    EPD_420_write_plane(0x24u,epd_buffer,EPD_PLANE_SIZE);
    if (page==EPD_FRAME_CLOCK) memset(epd_buffer,0,EPD_PLANE_SIZE);
    else epd_render_frame(1u,page,unix_time,reading,week_start,ota_percent,
                          ota_received,ota_total,ota_total_known,ota_failed);
    EPD_420_write_plane(0x26u,epd_buffer,EPD_PLANE_SIZE);
}

static uint8_t epd_write_partial_frame(uint8_t old_page,uint32_t old_unix,
                                       const battery_reading_t *old_reading,uint8_t old_week,
                                       uint8_t old_percent,uint32_t old_received,
                                       uint32_t old_total,uint8_t old_total_known,
                                       uint8_t old_failed,uint8_t page,uint32_t unix_time,
                                       const battery_reading_t *reading,uint8_t week_start,
                                       uint8_t percent,uint32_t received,uint32_t total,
                                       uint8_t total_known,uint8_t failed)
{
    epd_render_frame(0u,old_page,old_unix,old_reading,old_week,old_percent,
                     old_received,old_total,old_total_known,old_failed);
    EPD_420_write_bw_previous(epd_buffer);
    epd_render_frame(0u,page,unix_time,reading,week_start,percent,received,total,total_known,failed);
    if (page==EPD_FRAME_OTA)
        EPD_420_write_bw_window(epd_buffer,REF_OTA_PARTIAL_X,REF_OTA_PARTIAL_Y,
                                REF_OTA_PARTIAL_W,REF_OTA_PARTIAL_H);
    else
        EPD_420_write_bw_window(epd_buffer,REF_STATUS_PARTIAL_X,REF_STATUS_PARTIAL_Y,
                                REF_STATUS_PARTIAL_W,REF_STATUS_PARTIAL_H);
    return EPD_420_refresh_bw_start();
}

static void epd_check_display_voltage(uint32_t now)
{
    const battery_reading_t *reading;
    uint16_t sampled_mv;
    if (!now || (m_voltage_checkpoint_valid &&
        (now<m_voltage_checkpoint_time || now-m_voltage_checkpoint_time<VOLTAGE_CHECK_INTERVAL_SECONDS)))
        return;
    if (m_voltage_store_attempt && now>=m_voltage_store_attempt &&
        now-m_voltage_store_attempt<BATTERY_SAMPLE_INTERVAL_SECONDS)
        return;
    reading=battery_get_reading();
    if (!(reading->valid&BATTERY_READING_VOLTAGE_VALID)) return;
    sampled_mv=(uint16_t)(((uint32_t)reading->voltage_mv+5u)/10u*10u);
    m_voltage_store_attempt=now;
    if (bowtz_voltage_checkpoint_store(now,sampled_mv)) {
        m_voltage_checkpoint_time=now;
        m_voltage_checkpoint_mv=sampled_mv;
        m_voltage_checkpoint_valid=1u;
    }
}

static uint16_t epd_display_voltage_mv(void)
{
    return m_voltage_checkpoint_valid?m_voltage_checkpoint_mv:0u;
}

uint8_t epd_display_voltage_due(uint32_t unix_time)
{
    if (epd_update_state || !m_frame_valid || m_frame_page==EPD_FRAME_OTA) return 0u;
    epd_check_display_voltage(unix_time);
    return (uint8_t)(m_frame_reading.voltage_mv!=epd_display_voltage_mv());
}

static void epd_commit_frame(uint8_t page,uint32_t unix_time,
                             const battery_reading_t *reading,uint8_t week_start,
                             uint8_t percent,uint32_t received,uint32_t total,
                             uint8_t total_known,uint8_t failed)
{
    m_frame_page=page;
    m_frame_unix=unix_time;
    if (reading) m_frame_reading=*reading;
    m_frame_week_start=week_start;
    m_ota_percent=percent;
    m_ota_received=received;
    m_ota_total=total;
    m_ota_total_known=total_known;
    m_ota_failed=failed;
    m_frame_generation=EPD_420_generation;
    m_frame_valid=1u;
    epd_update_state=1u;
}

int16_t epd_panel_temperature_c(void)
{
    return m_panel_temperature_c;
}

static void epd_sample_panel(battery_reading_t *frame)
{
    int16_t degrees=EPD_420_temperature_c();
    m_panel_temperature_c=degrees;
    frame->valid&=BATTERY_READING_VOLTAGE_VALID;
    frame->temperature_centi_c=BATTERY_TEMPERATURE_UNKNOWN;
    if (degrees!=EPD_TEMP_UNKNOWN) {
        frame->temperature_centi_c=(int16_t)(degrees*100);
        frame->valid|=REF_UI_PANEL_TEMPERATURE_VALID;
    }
}

static void epd_display_page(uint8_t page,uint32_t unix_time,uint8_t ble_connected,
                             uint8_t week_start,uint8_t force_full)
{
    uint8_t partial=0u;
    battery_reading_t current={0u,BATTERY_TEMPERATURE_UNKNOWN,BATTERY_PERCENT_UNKNOWN,0u};
    (void)ble_connected;
    if (epd_update_state) return;
    epd_check_display_voltage(unix_time);
    current.voltage_mv=epd_display_voltage_mv();
    if (current.voltage_mv) {
        current.valid=BATTERY_READING_VOLTAGE_VALID;
        current.percent=get_battery_level(current.voltage_mv);
    }
    if (m_frame_valid && m_frame_page==page && m_frame_reading.voltage_mv!=current.voltage_mv)
        force_full=1u;
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    partial=(uint8_t)(!force_full && m_frame_valid && m_frame_page==page &&
        m_frame_generation==EPD_420_generation &&
        (page==EPD_FRAME_CLOCK || unix_time/86400u==m_frame_unix/86400u) &&
        (page!=EPD_FRAME_CLOCK || (m_clock_last_full_valid &&
         unix_time>=m_clock_last_full_unix &&
         unix_time-m_clock_last_full_unix<86400u)) &&
        (page!=EPD_FRAME_CALENDAR || week_start==m_frame_week_start) &&
        (page==EPD_FRAME_CLOCK || m_partial_count<REF_CLOCK_FULL_EVERY-1u));
    if (page==EPD_FRAME_CLOCK && BOWTZ_CLOCK_PARTIAL_RED_SAFE_FULL) partial=0u;
#else
    (void)force_full;
    (void)week_start;
#endif
    if (!partial) EPD_420_init();
    if (page==EPD_FRAME_CLOCK) epd_sample_panel(&current);
    if (partial) {
        uint8_t started;
#if BOWTZ_CLOCK_PARTIAL_REFRESH
        if (page==EPD_FRAME_CLOCK) {
            /* C7 needs the all-white red RAM sentinel across this monochrome page. */
            memset(epd_buffer,0xff,EPD_PLANE_SIZE);
            EPD_420_write_plane(0x26u,epd_buffer,EPD_PLANE_SIZE);
            epd_render_frame(0u,page,unix_time,&current,week_start,0u,0u,0u,0u,0u);
            EPD_420_write_plane(0x24u,epd_buffer,296u*EPD_LINE_BYTES);
            EPD_420_clock_partial_start();
            m_clock_partial_started=clock_time();
            started=1u;
        } else
#endif
            started=epd_write_partial_frame(m_frame_page,m_frame_unix,&m_frame_reading,
                m_frame_week_start,m_ota_percent,m_ota_received,m_ota_total,
                m_ota_total_known,m_ota_failed,page,unix_time,&current,week_start,
                0u,0u,0u,0u,0u);
        if (started) {
            if (m_partial_count<255u) ++m_partial_count;
            m_partial_pending=page==EPD_FRAME_CLOCK?2u:1u;
            epd_commit_frame(page,unix_time,&current,week_start,0u,0u,0u,0u,0u);
            return;
        }
        EPD_420_init();
    }
    epd_write_full_frame(page,unix_time,&current,week_start,0u,0u,0u,0u,0u);
    EPD_420_refresh_start();
    if (page==EPD_FRAME_CLOCK) {
        m_clock_last_full_unix=unix_time;m_clock_last_full_valid=1u;
    }
    m_partial_count=0u;
    m_partial_pending=0u;
    epd_commit_frame(page,unix_time,&current,week_start,0u,0u,0u,0u,0u);
}

void epd_display(uint32_t unix_time,uint8_t ble_connected,uint16_t battery_mv,uint8_t force_full)
{
    (void)battery_mv;
    epd_display_page(EPD_FRAME_CLOCK,unix_time,ble_connected,1u,force_full);
}

void epd_display_calendar(uint32_t local_unix_time,uint8_t ble_connected,uint8_t week_start)
{
    epd_display_page(EPD_FRAME_CALENDAR,local_unix_time,ble_connected,week_start,0u);
}

void epd_display_device_info(uint32_t unix_time)
{
    epd_display_page(EPD_FRAME_DEVICE_INFO,unix_time,0u,1u,1u);
}

void epd_ota_recovery_display(void)
{
    m_ota_recovery_mode=1u;
    epd_ota_display(0u,0u,0u,0u);
}

static void epd_ota_display_internal(uint32_t received_bytes,uint32_t total_bytes,uint8_t total_known,uint8_t failed)
{
    uint8_t percent=0u,partial=0u;
    uint32_t now_received=received_bytes;
    battery_reading_t current=*battery_get_reading();
    if (epd_update_state) return;
    if (total_known && total_bytes) {
        percent=(uint8_t)((received_bytes*100u)/total_bytes);
        if (percent>100u) percent=100u;
        if (!failed && !m_ota_message && percent==100u) percent=99u;
        if (now_received>total_bytes) now_received=total_bytes;
    } else total_known=0u;
    partial=(uint8_t)(m_frame_valid && m_frame_page==EPD_FRAME_OTA &&
        m_frame_generation==EPD_420_generation &&
        (m_ota_message ? m_partial_count<6u : m_partial_count<REF_CLOCK_FULL_EVERY-1u));
    if (!partial) EPD_420_init();
    epd_sample_panel(&current);
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    if (partial && m_ota_message) {
        memset(epd_buffer,0xff,EPD_PLANE_SIZE);
        EPD_420_write_plane(0x26u,epd_buffer,EPD_PLANE_SIZE);
        epd_render_frame(0u,EPD_FRAME_OTA,m_frame_unix,&current,m_frame_week_start,
                         percent,now_received,total_bytes,total_known,failed);
        EPD_420_write_plane(0x24u,epd_buffer,296u*EPD_LINE_BYTES);
        EPD_420_clock_partial_start();
        m_clock_partial_started=clock_time();
        m_partial_pending=2u;
        ++m_partial_count;
        epd_commit_frame(EPD_FRAME_OTA,m_frame_unix,&current,m_frame_week_start,
                         percent,now_received,total_bytes,total_known,failed);
        return;
    }
#endif
    if (partial && epd_write_partial_frame(m_frame_page,m_frame_unix,&m_frame_reading,
            m_frame_week_start,m_ota_percent,m_ota_received,m_ota_total,
            m_ota_total_known,m_ota_failed,EPD_FRAME_OTA,m_frame_unix,
            &current,m_frame_week_start,percent,now_received,total_bytes,
            total_known,failed)) {
        ++m_partial_count;
        m_partial_pending=1u;
        epd_commit_frame(EPD_FRAME_OTA,m_frame_unix,&current,m_frame_week_start,
                         percent,now_received,total_bytes,total_known,failed);
        return;
    }
    if (partial) EPD_420_init();
    epd_write_full_frame(EPD_FRAME_OTA,m_frame_unix,&current,m_frame_week_start,
                         percent,now_received,total_bytes,total_known,failed);
    EPD_420_refresh_start();
    m_partial_count=0u;
    m_partial_pending=0u;
    epd_commit_frame(EPD_FRAME_OTA,m_frame_unix,&current,m_frame_week_start,
                     percent,now_received,total_bytes,total_known,failed);
}

void epd_ota_display(uint32_t received_bytes,uint32_t total_bytes,uint8_t total_known,uint8_t failed)
{
    m_ota_message=0;
    epd_ota_display_internal(received_bytes,total_bytes,total_known,failed);
}

void epd_ota_display_text(uint32_t received_bytes,uint32_t total_bytes,uint8_t total_known,const char *message)
{
    m_ota_message=message;
    epd_ota_display_internal(received_bytes,total_bytes,total_known,0u);
    m_ota_message=0;
}

uint8_t epd_state_handler(void)
{
#if BOWTZ_CLOCK_PARTIAL_REFRESH
    if (epd_update_state && m_partial_pending==2u) {
        uint32_t now=clock_time();
        uint32_t elapsed=now-m_clock_partial_started;
        if (elapsed<CLOCK_FAST_SETTLE_MS*CLOCK_16M_SYS_TIMER_CLK_1MS) return 1u;
        EPD_420_clock_partial_finish();
        m_partial_pending=0u;
        epd_update_state=0u;
        return 0u;
    }
#endif
    if (epd_update_state && !EPD_420_is_busy()) {
        if (m_partial_pending) {
            epd_write_full_frame(m_frame_page,m_frame_unix,&m_frame_reading,
                m_frame_week_start,m_ota_percent,m_ota_received,m_ota_total,
                m_ota_total_known,m_ota_failed);
            m_partial_pending=0u;
        }
        EPD_420_sleep();
        epd_update_state=0u;
    }
    return epd_update_state;
}
