#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define WZBZ_HOST_TEST 1
#include "epd.h"
#include "battery.h"
#include "reference_ui.h"
#include "wzbz_compat.h"
#include "wzbz_storage.h"
#include "stack/ble/ble.h"
#include "storage_stubs/storage_stub.h"

uint8_t epd_buffer[EPD_PLANE_SIZE];
uint8_t epd_update_state;
static uint8_t last_notify[64];
static uint8_t last_notify_len;
static uint16_t last_notify_handle;
static uint16_t plane_writes;
static uint16_t refresh_starts;
uint8_t mac_public[6] = {0x38u, 0xc1u, 0xa4u, 0x01u, 0x02u, 0x03u};
static uint16_t calendar_draws;
static uint16_t clock_draws;
static int16_t applied_offset;
static uint32_t current_time = 1790000000u;
static battery_reading_t reading = {3000u, 2000, 50u, BATTERY_READING_VOLTAGE_VALID | BATTERY_READING_TEMPERATURE_VALID};

uint8_t bls_att_pushNotifyData(uint16_t handle, uint8_t *data, int length)
{
    assert(length > 0 && length <= (int)sizeof(last_notify));
    last_notify_handle = handle;
    last_notify_len = (uint8_t)length;
    memcpy(last_notify, data, (size_t)length);
    return 0u;
}

uint32_t get_time(void) { return current_time; }
void set_time(uint32_t value) { current_time = value; }
const battery_reading_t *battery_get_reading(void) { return &reading; }
uint16_t get_battery_mv(void) { return reading.voltage_mv; }
void battery_set_temperature_offset_centi_c(int16_t value) { applied_offset = value; }
void epd_buffer_clear(void) { memset(epd_buffer, 0, sizeof(epd_buffer)); }
void epd_pixel(int16_t x, int16_t y) { (void)x; (void)y; }
void epd_invalidate_reference_frame(void) {}
void EPD_420_init(void) {}
void EPD_420_write_plane(uint8_t command, const uint8_t *buffer, int length)
{ assert((command == 0x24u || command == 0x26u) && length == EPD_PLANE_SIZE && buffer); ++plane_writes; }
void EPD_420_refresh_start(void) { ++refresh_starts; }
void epd_display(uint32_t now, uint8_t connected, uint16_t mv, uint8_t force_full)
{ (void)now; (void)connected; (void)mv; (void)force_full; ++clock_draws; epd_update_state = 1u; }
void epd_display_calendar(uint32_t now, uint8_t connected, uint8_t week)
{ (void)now; (void)connected; (void)week; ++calendar_draws; epd_update_state = 1u; }
void epd_calendar_display(uint32_t now, uint8_t connected, uint8_t week)
{ (void)now; (void)connected; (void)week; }
int16_t ref_ui_text(const char *text, int16_t x, int16_t y, uint8_t size, uint8_t ink)
{ (void)text; (void)x; (void)y; (void)size; (void)ink; return 0; }
void ref_ui_rect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t value)
{ (void)x; (void)y; (void)w; (void)h; (void)value; }
void ref_ui_pixel(int16_t x, int16_t y, uint8_t value) { (void)x; (void)y; (void)value; }

static void send(const uint8_t *data, uint8_t length)
{
    rf_packet_att_write_t packet;
    memset(&packet, 0, sizeof(packet));
    packet.l2capLen = (uint16_t)length + 3u;
    memcpy(&packet.value, data, length);
    assert(wzbz_compat_write(&packet) == 0);
}

static uint32_t crc_zeros(uint32_t count)
{
    uint32_t crc = 0xffffffffu;
    uint32_t i;
    uint8_t bit;
    for (i = 0u; i < count; ++i) {
        crc ^= 0u;
        for (bit = 0u; bit < 8u; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return crc ^ 0xffffffffu;
}

int main(void)
{
    uint8_t packet[240];
    uint8_t compressed[300];
    uint32_t raw_crc = crc_zeros(WZBZ_TABLE_RAW_SIZE);
    uint32_t remaining = WZBZ_TABLE_RAW_SIZE;
    uint16_t compressed_length = 0u;
    uint16_t i;
    uint16_t before_planes;
    storage_stub_reset();
    wzbz_compat_init();
    wzbz_compat_ccc[0] = 1u;

    packet[0] = 0xe7u;
    send(packet, 1u);
    assert(last_notify_handle == WZBZ_CMD_OUT_DP_H && last_notify[0] == 0xe7u && last_notify_len == 7u);

    packet[0] = 0xfbu;
    packet[1] = 230u;
    packet[2] = 0u;
    send(packet, 3u);
    packet[0] = 0x0bu;
    send(packet, 1u);
    assert(last_notify[0] == 0x0bu && last_notify[34] == 30u && applied_offset == 300);

    packet[0] = 0xe9u;
    packet[1] = 2u;
    packet[2] = 0u;
    packet[3] = 12u;
    packet[4] = 31u;
    packet[5] = 1u;
    packet[6] = 1u;
    send(packet, 7u);
    assert(last_notify[0] == 0xe9u && last_notify[2] == 0u);
    memset(packet, 0, sizeof(packet));
    packet[0] = 0xe9u; packet[1] = 3u; packet[2] = 0u; packet[3] = 1u;
    packet[6] = 0x80u;
    send(packet, 198u);
    assert(last_notify[0] == 0xe9u && last_notify[2] == 0u);
    packet[0] = 0xe9u; packet[1] = 5u; packet[2] = 0u; packet[3] = 0u;
    send(packet, 4u);
    wzbz_compat_process(current_time + 2u, 0u);
    wzbz_compat_init();
    wzbz_compat_ccc[0] = 1u;
    packet[0] = 0x0bu; send(packet, 1u);
    assert(last_notify[35] == 12u && last_notify[36] == 31u && last_notify[37] == 0u);
    assert(applied_offset == 300);

    while (remaining) {
        uint32_t run = remaining > 130u ? 130u : remaining;
        compressed[compressed_length++] = (uint8_t)(0x80u | (run - 3u));
        compressed[compressed_length++] = 0u;
        remaining -= run;
    }
    packet[0] = 0xe8u;
    packet[1] = 1u;
    packet[2] = (uint8_t)WZBZ_TABLE_RAW_SIZE;
    packet[3] = (uint8_t)(WZBZ_TABLE_RAW_SIZE >> 8);
    packet[4] = (uint8_t)raw_crc;
    packet[5] = (uint8_t)(raw_crc >> 8);
    packet[6] = (uint8_t)(raw_crc >> 16);
    packet[7] = (uint8_t)(raw_crc >> 24);
    packet[8] = 1u;
    send(packet, 9u);
    assert(last_notify[0] == 0xe8u && last_notify[1] == 1u && last_notify[2] == 0u);
    packet[0] = 0xe8u;
    packet[1] = 2u;
    packet[2] = 0u;
    packet[3] = 0u;
    memcpy(packet + 4, compressed, compressed_length);
    send(packet, (uint8_t)(compressed_length + 4u));
    packet[0] = 0xe8u;
    packet[1] = 3u;
    send(packet, 2u);
    assert(last_notify[0] == 0xe8u && last_notify[1] == 3u && last_notify[2] == 0u);
    assert(wzbz_storage_valid());

    packet[0] = 0xe1u;
    packet[1] = 3u;
    send(packet, 2u);
    before_planes = plane_writes;
    wzbz_compat_process(current_time, 0u);
    assert(wzbz_compat_scene() == 3u && epd_update_state && plane_writes == before_planes + 2u);
    epd_update_state = 0u;

    packet[0] = 0x05u;
    send(packet, 1u);
    assert(wzbz_compat_scene() == 5u && wzbz_compat_active());
    refresh_starts = 0u;
    before_planes = plane_writes;
    packet[0] = 0x07u;
    for (i = 0u; i < 20u; ++i) packet[i + 1u] = (uint8_t)i;
    send(packet, 21u);
    packet[0] = 0x0bu;
    send(packet, 1u);
    assert(last_notify[0] == 0x0bu && last_notify[4] == 0u && last_notify[5] == 20u);
    packet[0] = 0x08u;
    send(packet, 1u);
    wzbz_compat_process(current_time, 0u);
    assert(refresh_starts == 1u && plane_writes == before_planes);

    puts("WZBZ compatibility routing, settings, table upload and scene integration: PASS");
    return 0;
}
