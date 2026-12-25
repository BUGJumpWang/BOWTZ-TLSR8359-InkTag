#include <stdint.h>
#if defined(WZBZ_HOST_TEST)
#include <string.h>
#else
#include "tl_common.h"
#include "app_config.h"
#endif
#include "stack/ble/ble.h"
#include "epd.h"
#include "epd_calendar.h"
#include "battery.h"
#include "time.h"
#include "reference_calendar.h"
#include "wzbz_compat.h"
#include "wzbz_scene_ui.h"
#include "wzbz_storage.h"
#include "wzbz_legacy_ota.h"

#ifndef WZBZ_CMD_OUT_DP_H
#error WZBZ_CMD_OUT_DP_H must be supplied by app_config.h
#endif

#define WZBZ_NOTIFY_HANDLE ((uint16_t)WZBZ_CMD_OUT_DP_H)
#define WZBZ_IMAGE_MAX_BYTES (2u * EPD_PLANE_SIZE)
#define WZBZ_TABLE_ENCODED_CAPACITY (0x4000u - 20u)
#define WZBZ_EVENT_SOLAR 1u

extern uint8_t mac_public[6];
static wzbz_settings_t saved;
static char mac_text[18];
static uint8_t active;
static uint8_t scene;
static uint8_t pending;
static uint8_t week_start = 1u;
static uint8_t stream_plane = 0x24u;
static uint8_t page_bitmap_ready;
static uint8_t refresh_count;
static uint32_t stream_written;
static uint32_t plane_written;
static uint8_t table_checked;
static uint8_t table_available;
static uint32_t table_cache_base = 0xffffffffu;
static uint32_t last_draw;
static uint32_t settings_save_at;
static uint8_t settings_dirty;
static uint8_t reply[48];
uint8_t wzbz_compat_ccc[2];

static uint32_t read_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
        ((uint32_t)p[2] << 8) | p[3];
}

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t read_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int16_t read_i16(const uint8_t *p)
{
    return (int16_t)read_le16(p);
}

static void write_be32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static void write_le16(uint8_t *p, int16_t value)
{
    uint16_t u = (uint16_t)value;
    p[0] = (uint8_t)u;
    p[1] = (uint8_t)(u >> 8);
}

static void notify_reply(uint8_t length)
{
    if (wzbz_compat_ccc[0] & 1u)
        (void)bls_att_pushNotifyData(WZBZ_NOTIFY_HANDLE, reply, length);
}

static void status_reply(uint8_t command, uint8_t subcommand, uint8_t status)
{
    reply[0] = command;
    reply[1] = subcommand;
    reply[2] = status;
    notify_reply(3u);
}

static int save_settings(void)
{
    return wzbz_settings_save(&saved);
}

static void mark_settings_dirty(uint32_t now)
{
    settings_dirty = 1u;
    settings_save_at = now + 2u;
}

static void set_defaults(void)
{
    uint8_t i;
    memset(&saved, 0, sizeof(saved));
    for (i = 0u; i < 6u; ++i) saved.countdown_slots[i] = 0xffu;
    saved.week_start = 1u;
    saved.power_settings[0] = 1u;
    saved.power_settings[5] = 1u;
    saved.power_settings[9] = 10u;
}

void wzbz_compat_init(void)
{
    active = 0u;
    scene = 1u;
    pending = 0u;
    stream_written = 0u;
    plane_written = 0u;
    table_checked = 0u;
    table_cache_base = 0xffffffffu;
    settings_dirty = 0u;
    page_bitmap_ready = 0u;
    last_draw = 0u;
    memset(wzbz_compat_ccc, 0, sizeof(wzbz_compat_ccc));
    if (!wzbz_settings_load(&saved)) {
        set_defaults();
        (void)save_settings();
    }
    week_start = saved.week_start;
    battery_set_temperature_offset_centi_c((int16_t)saved.temperature_offset * 10);
    {
        static const char hex[] = "0123456789ABCDEF";
        uint8_t i;
        for (i = 0u; i < 6u; ++i) {
            mac_text[i * 3u] = hex[mac_public[i] >> 4];
            mac_text[i * 3u + 1u] = hex[mac_public[i] & 0x0fu];
            if (i < 5u) mac_text[i * 3u + 2u] = ':';
        }
        mac_text[17] = 0;
    }
}

static uint8_t table_byte(void *context, uint32_t index)
{
    static uint8_t cache[400];
    uint32_t base = (index / sizeof(cache)) * sizeof(cache);
    uint16_t length;
    (void)context;
    if (index >= WZBZ_TABLE_RAW_SIZE) return 0u;
    if (!table_checked) { table_available = (uint8_t)wzbz_storage_valid(); table_checked = 1u; }
    if (!table_available) return 0u;
    if (base != table_cache_base) {
        length = (uint16_t)(WZBZ_TABLE_RAW_SIZE - base);
        if (length > sizeof(cache)) length = sizeof(cache);
        if (!wzbz_storage_read(base, cache, length)) return 0u;
        table_cache_base = base;
    }
    return cache[index - table_cache_base];
}

static uint32_t next_event_time(const wzbz_event_date_t *event, uint32_t now)
{
    uint32_t today = now / 86400u;
    uint32_t day;
    ref_date_t date;
    if (!event || !event->month || !event->day) return now;
    if (event->calendar == WZBZ_EVENT_SOLAR) {
        uint16_t year;
        ref_date_from_days(today, &date);
        for (year = date.year; year <= (uint16_t)(date.year + 1u); ++year) {
            uint8_t max_day = ref_month_days(year, event->month);
            uint8_t target_day = event->day > max_day ? max_day : event->day;
            uint32_t target = ref_date_days(year, event->month, target_day) * 86400u;
            if (target > now) return target;
        }
        return now;
    }
    for (day = today; day < today + 800u; ++day) {
        ref_date_from_days(day, &date);
        if (date.lunar_valid && date.lunar_month == event->month &&
            date.lunar_day == event->day && day * 86400u > now)
            return day * 86400u;
    }
    return now;
}

static void draw_custom_scene(uint32_t now)
{
    wzbz_scene_ui_input_t input;
    const battery_reading_t *reading = battery_get_reading();
    ref_date_t date;
    uint8_t slot = saved.countdown_slots[0];
    char event_name[16];
    uint32_t event_time = now;
    const wzbz_event_date_t *event = 0;
    const uint8_t *bitmap = 0;
    if (slot < WZBZ_EVENT_COUNT) {
        event = &saved.events[slot];
        bitmap = saved.label_bitmaps[slot];
        event_time = next_event_time(event, now);
        event_name[0] = 'E'; event_name[1] = 'V'; event_name[2] = 'T'; event_name[3] = ' ';
        event_name[4] = (char)('1' + slot); event_name[5] = 0;
    } else {
        event_name[0] = 'E'; event_name[1] = 'V'; event_name[2] = 'E';
        event_name[3] = 'N'; event_name[4] = 'T'; event_name[5] = 0;
    }
    memset(&input, 0, sizeof(input));
    input.scene = scene;
    input.plane = 0u;
    input.now_seconds = now;
    input.reading = reading;
    input.mac_address = mac_text;
    input.device_address = "BOWTZ";
    input.event_name = event_name;
    input.event_bitmap = bitmap;
    input.event_time_seconds = event_time;
    ref_date_from_days(now / 86400u, &date);
    input.timetable_weekday = date.weekday;
    input.timetable_get_byte = table_byte;
    input.timetable_context = 0;

    EPD_420_init();
    epd_buffer_clear();
    input.plane = 0u;
    (void)wzbz_scene_ui_render(&input);
    EPD_420_write_plane(0x24u, epd_buffer, EPD_PLANE_SIZE);
    epd_buffer_clear();
    input.plane = 1u;
    (void)wzbz_scene_ui_render(&input);
    EPD_420_write_plane(0x26u, epd_buffer, EPD_PLANE_SIZE);
    EPD_420_refresh_start();
    epd_update_state = 1u;
    epd_invalidate_reference_frame();
    page_bitmap_ready = 1u;
    ++refresh_count;
    last_draw = now;
}

static void draw_selected_scene(uint32_t now, uint8_t connected)
{
    if (scene == 5u) {
        EPD_420_refresh_start();
        epd_update_state = 1u;
        last_draw = now;
        ++refresh_count;
    } else if (scene == 1u) {
        epd_display(now, connected, get_battery_mv(), 1u);
        last_draw = now;
        ++refresh_count;
    } else if (scene == 2u) {
        epd_display_calendar(now, connected, week_start);
        last_draw = now;
        ++refresh_count;
    } else {
        draw_custom_scene(now);
    }
    pending = 0u;
}

static void read_status(void)
{
    const battery_reading_t *reading = battery_get_reading();
    uint8_t flags = 0u;
    uint8_t i;
    memset(reply, 0, 43u);
    reply[0] = 0x0bu;
    reply[1] = scene;
    reply[2] = page_bitmap_ready;
    reply[3] = pending;
    reply[4] = (uint8_t)(stream_written >> 8);
    reply[5] = (uint8_t)stream_written;
    reply[6] = refresh_count;
    reply[7] = epd_update_state;
    reply[12] = 251u;
    reply[17] = epd_update_state ? 0x40u : 0u;
    reply[18] = 0xffu;
    reply[20] = 0xffu;
    reply[21] = 0xffu;
    reply[30] = (uint8_t)(scene == 5u);
    reply[34] = (uint8_t)saved.temperature_offset;
    reply[35] = saved.events[0].month;
    reply[36] = saved.events[0].day;
    reply[37] = saved.countdown_slots[0] == 0xffu ? 0u : saved.countdown_slots[0];
    if (saved.events[0].month) flags |= 0x01u;
    if (reading->valid & BATTERY_READING_TEMPERATURE_VALID) flags |= 0x02u;
    if (settings_dirty) flags |= 0x04u;
    if (saved.week_start != week_start) flags |= 0x10u;
    if (saved.events[0].calendar == WZBZ_EVENT_SOLAR) flags |= 0x20u;
    if (wzbz_storage_valid()) flags |= 0x40u;
    reply[41] = flags;
    reply[42] = scene <= 4u ? scene : 1u;
    for (i = 0u; i < WZBZ_EVENT_COUNT; ++i) if (saved.events[i].month) break;
    (void)i;
    notify_reply(43u);
}

static void read_version(void)
{
    reply[0] = 0xfeu;
    reply[1] = 5u;
    reply[2] = 3u;
    reply[3] = 9u;
    reply[4] = 16u;
    reply[5] = 43u;
    reply[6] = (uint8_t)(WZBZ_IMAGE_MAX_BYTES >> 8);
    reply[7] = (uint8_t)WZBZ_IMAGE_MAX_BYTES;
    notify_reply(8u);
}

static void read_device_clock(uint32_t now)
{
    ref_date_t date;
    ref_date_from_days(now / 86400u, &date);
    reply[0] = 0x0du;
    write_be32(reply + 1, now);
    reply[5] = (uint8_t)(date.year >> 8);
    reply[6] = (uint8_t)date.year;
    reply[7] = date.month;
    reply[8] = date.day;
    reply[9] = date.weekday;
    reply[10] = scene;
    notify_reply(11u);
}

static void read_precise_clock(uint32_t now)
{
    reply[0] = 0xe7u;
    write_be32(reply + 1, now);
    reply[5] = 0u;
    reply[6] = 0u;
    notify_reply(7u);
}

static void read_time_trim(void)
{
    memset(reply, 0, 20u);
    reply[0] = 0xe6u;
    write_le16(reply + 1, saved.sleep_trim);
    reply[5] = (uint8_t)saved.awake_trim;
    reply[6] = (uint8_t)((uint16_t)saved.awake_trim >> 8);
    write_le16(reply + 18, saved.awake_trim);
    notify_reply(20u);
}

static void handle_image_data(const uint8_t *data, uint16_t length)
{
    uint16_t i;
    for (i = 0u; i < length; ++i) {
        epd_buffer[plane_written] = (uint8_t)~data[i];
        ++plane_written;
        ++stream_written;
        if (plane_written == EPD_PLANE_SIZE) {
            EPD_420_write_plane(stream_plane, epd_buffer, EPD_PLANE_SIZE);
            stream_plane = stream_plane == 0x24u ? 0x26u : 0x24u;
            plane_written = 0u;
            epd_buffer_clear();
        }
    }
}

static void handle_timetable(const uint8_t *data, uint8_t length)
{
    uint8_t sub = length > 1u ? data[1] : 0xffu;
    if (sub == 1u && length >= 9u) {
        uint32_t crc = read_le32(data + 4);
        if (read_le16(data + 2) != WZBZ_TABLE_RAW_SIZE ||
            data[8] & 0xfeu || !wzbz_storage_begin(WZBZ_TABLE_ENCODED_CAPACITY, crc)) {
            status_reply(0xe8u, sub, 1u);
            return;
        }
        status_reply(0xe8u, sub, 0u);
    } else if (sub == 2u && length > 4u) {
        uint16_t offset = read_le16(data + 2);
        uint16_t payload = (uint16_t)(length - 4u);
        if (!wzbz_storage_write(offset, data + 4, payload)) status_reply(0xe8u, sub, 4u);
    } else if (sub == 3u && length == 2u) {
        uint8_t ok = (uint8_t)wzbz_storage_finish();
        table_checked = 0u;
        table_cache_base = 0xffffffffu;
        status_reply(0xe8u, sub, ok ? 0u : 2u);
    } else {
        status_reply(0xe8u, sub, 1u);
    }
}

static void handle_events(const uint8_t *data, uint8_t length)
{
    uint8_t sub, index;
    if (length < 3u) return;
    sub = data[1];
    index = data[2];
    if (index >= WZBZ_EVENT_COUNT) {
        status_reply(0xe9u, sub, 1u);
        return;
    }
    if (sub == 2u && length >= 7u) {
        if (data[3]) {
            saved.events[index].month = data[3];
            saved.events[index].day = data[4];
            saved.events[index].calendar = data[5];
            saved.events[index].kind = data[6];
        } else {
            memset(&saved.events[index], 0, sizeof(saved.events[index]));
        }
    } else if (sub == 3u && length >= 6u) {
        if (data[3]) {
            if (length < 198u) { status_reply(0xe9u, sub, 1u); return; }
            memcpy(saved.label_bitmaps[index], data + 6, WZBZ_LABEL_BITMAP_SIZE);
        } else {
            memset(saved.label_bitmaps[index], 0, WZBZ_LABEL_BITMAP_SIZE);
        }
    } else if (sub == 4u) {
        memset(&saved.events[index], 0, sizeof(saved.events[index]));
        memset(saved.label_bitmaps[index], 0, WZBZ_LABEL_BITMAP_SIZE);
    } else if (sub == 5u && length >= 4u) {
        uint8_t slot = data[3];
        if (slot >= WZBZ_EVENT_COUNT && slot != 0xffu) {
            status_reply(0xe9u, sub, 1u);
            return;
        }
        saved.countdown_slots[index < 6u ? index : 0u] = slot;
    } else {
        status_reply(0xe9u, sub, 1u);
        return;
    }
    mark_settings_dirty(get_time());
    status_reply(0xe9u, sub, 0u);
}

static void handle_write(const uint8_t *data, uint8_t length, uint32_t now)
{
    uint8_t command = data[0];
    uint16_t image_length;
    switch (command) {
    case 0x05u:
        pending = 0u;
        stream_written = 0u;
        plane_written = 0u;
        stream_plane = 0x24u;
        page_bitmap_ready = 0u;
        scene = 5u;
        EPD_420_init();
        active = 1u;
        epd_buffer_clear();
        return;
    case 0x06u:
        if (length >= 2u && (data[1] == 0x24u || data[1] == 0x26u)) {
            stream_plane = data[1];
            plane_written = 0u;
            epd_buffer_clear();
        }
        return;
    case 0x07u:
        if (length > 1u && stream_written + length - 1u <= WZBZ_IMAGE_MAX_BYTES)
            handle_image_data(data + 1, (uint16_t)(length - 1u));
        return;
    case 0x08u:
        pending = 1u;
        page_bitmap_ready = (uint8_t)(stream_written >= WZBZ_IMAGE_MAX_BYTES);
        return;
    case 0x0au:
        if (length >= 3u && (data[1] == 0x24u || data[1] == 0x26u)) {
            image_length = EPD_PLANE_SIZE;
            memset(epd_buffer, (uint8_t)~data[2], image_length);
            EPD_420_write_plane(data[1], epd_buffer, EPD_PLANE_SIZE);
            if (stream_written + EPD_PLANE_SIZE <= WZBZ_IMAGE_MAX_BYTES)
                stream_written += EPD_PLANE_SIZE;
            page_bitmap_ready = (uint8_t)(stream_written >= WZBZ_IMAGE_MAX_BYTES);
        }
        return;
    case 0x0bu:
        read_status();
        return;
    case 0x0du:
        read_device_clock(now);
        return;
    case 0x0fu:
        reply[0] = 0x8fu;
        notify_reply(1u);
        return;
    case 0xddu:
        if (length >= 5u) {
            set_time(read_be32(data + 1));
            pending = 1u;
        }
        return;
    case 0xe1u:
        if (length >= 2u && data[1] <= 6u) {
            scene = data[1];
            active = 1u;
            pending = (uint8_t)(scene != 6u);
            stream_written = 0u;
            plane_written = 0u;
        }
        return;
    case 0xe2u:
        pending = 1u;
        return;
    case 0xe3u:
        if (length >= 2u && data[1] < WZBZ_EVENT_COUNT) {
            saved.countdown_slots[0] = data[1];
            mark_settings_dirty(now);
            if (scene == 4u) pending = 1u;
        }
        return;
    case 0xe4u:
        if (length >= 4u && data[1] <= 12u && data[2] <= 31u && data[3] <= 1u) {
            saved.events[0].month = data[1];
            saved.events[0].day = data[2];
            saved.events[0].calendar = data[3];
            saved.events[0].kind = 0u;
            mark_settings_dirty(now);
        }
        return;
    case 0xe6u:
        if (length == 1u) read_time_trim();
        else if (length >= 4u) {
            int16_t value = read_i16(data + 2);
            if (data[1] == 1u && value != (int16_t)0x8000) saved.sleep_trim = value;
            else if (data[1] == 4u && value >= -500 && value <= 500) saved.awake_trim = value;
            else { status_reply(0xe6u, data[1], 1u); return; }
            mark_settings_dirty(now);
            status_reply(0xe6u, data[1], 0u);
        }
        return;
    case 0xe7u:
        read_precise_clock(now);
        return;
    case 0xe8u:
        handle_timetable(data, length);
        return;
    case 0xe9u:
        handle_events(data, length);
        return;
    case 0xeau:
        if (length >= 2u) {
            week_start = data[1] ? 1u : 0u;
            saved.week_start = week_start;
            mark_settings_dirty(now);
        } else {
            reply[0] = 0xeau;
            reply[1] = week_start;
            notify_reply(2u);
        }
        if (scene == 2u) pending = 1u;
        return;
    case 0xebu:
        if (length >= 11u) {
            memcpy(saved.power_settings, data + 1, sizeof(saved.power_settings));
            mark_settings_dirty(now);
            status_reply(0xebu, 0u, 0u);
        } else {
            reply[0] = 0xebu;
            memcpy(reply + 1, saved.power_settings, sizeof(saved.power_settings));
            notify_reply(11u);
        }
        return;
    case 0xfbu:
        if (length >= 3u) {
            int16_t desired = (int16_t)(read_i16(data + 1) * 10);
            int16_t current = battery_get_reading()->temperature_centi_c;
            int16_t offset;
            int16_t tenths;
            if (current == BATTERY_TEMPERATURE_UNKNOWN) return;
            offset = (int16_t)(desired - current);
            tenths = (int16_t)((offset >= 0 ? offset + 5 : offset - 5) / 10);
            tenths = (int16_t)(tenths + saved.temperature_offset);
            if (tenths < -128) tenths = -128;
            if (tenths > 127) tenths = 127;
            saved.temperature_offset = (int8_t)tenths;
            battery_set_temperature_offset_centi_c((int16_t)tenths * 10);
            mark_settings_dirty(now);
            status_reply(0xfbu, 0u, 0u);
        }
        return;
    case 0xfeu:
        read_version();
        return;
    default:
        return;
    }
}

int wzbz_compat_write(void *packet)
{
    rf_packet_att_write_t *request;
    uint8_t length;
    if (!packet) return -1;
    request = (rf_packet_att_write_t *)packet;
    if (request->l2capLen < 4u) return -1;
    length = (uint8_t)(request->l2capLen - 3u);
    handle_write(&request->value, length, get_time());
    return 0;
}

uint8_t wzbz_compat_active(void) { return active; }
uint8_t wzbz_compat_scene(void) { return scene; }

void wzbz_compat_process(uint32_t now, uint8_t connected)
{
    uint8_t due = 0u;
    if (settings_dirty && (int32_t)(now - settings_save_at) >= 0 && !epd_update_state) {
        if (save_settings()) settings_dirty = 0u;
        settings_save_at = now + 5u;
    }
    if (!active || epd_update_state || scene == 6u) return;
    if (pending) {
        draw_selected_scene(now, connected);
        return;
    }
    if (scene == 0u && (uint32_t)(now - last_draw) >= 300u) due = 1u;
    else if (scene == 1u && now / 60u != last_draw / 60u) due = 1u;
    else if (scene == 2u && now / 86400u != last_draw / 86400u) due = 1u;
    else if (scene == 3u && now / 86400u != last_draw / 86400u) due = 1u;
    else if (scene == 4u && now / 60u != last_draw / 60u) due = 1u;
    if (due) draw_selected_scene(now, connected);
}

void wzbz_compat_deactivate(void)
{
    active = 0u;
    pending = 0u;
    page_bitmap_ready = 0u;
    stream_written = 0u;
    epd_invalidate_reference_frame();
}
