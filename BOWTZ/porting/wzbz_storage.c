#include "wzbz_storage.h"
#include <string.h>

extern void flash_read_page(unsigned long addr, unsigned long len, unsigned char *data);
extern void flash_write_page(unsigned long addr, unsigned long len, unsigned char *data);
extern void flash_erase_sector(unsigned long addr);

#define STORAGE_HEADER_SIZE 20u
#define STORAGE_PARTITION_SIZE 0x4000u
#define SETTINGS_RECORD_SIZE 1992u
#define SETTINGS_MAGIC 0x31535a57u
#define TABLE_MAGIC 0x31545a57u

typedef struct {
    uint8_t data[256];
    uint32_t base;
    uint32_t valid;
    uint32_t pos;
    uint32_t limit;
} byte_reader_t;

static uint8_t settings_record[SETTINGS_RECORD_SIZE];
static int table_valid_cache = -1;
static uint8_t stream_active;
static uint32_t stream_capacity;
static uint32_t stream_written;
static uint32_t stream_crc;
static uint32_t encoded_length;

static uint32_t crc_step(uint32_t crc, const uint8_t *data, uint32_t length)
{
    uint32_t i;
    uint8_t bit;
    for (i = 0u; i < length; ++i) {
        crc ^= data[i];
        for (bit = 0u; bit < 8u; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0u);
    }
    return crc;
}

static uint32_t crc32(const uint8_t *data, uint32_t length)
{
    return crc_step(0xffffffffu, data, length) ^ 0xffffffffu;
}

static void put_u32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put_i16(uint8_t *p, int16_t value)
{
    uint16_t u = (uint16_t)value;
    p[0] = (uint8_t)u;
    p[1] = (uint8_t)(u >> 8);
}

static int16_t get_i16(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void erase_range(uint32_t address, uint32_t length)
{
    while (length) {
        flash_erase_sector(address);
        address += 4096u;
        length -= 4096u;
    }
}

static int reader_next(byte_reader_t *reader, uint8_t *value)
{
    if (reader->pos >= reader->limit) return 0;
    if (reader->pos < reader->base || reader->pos >= reader->base + reader->valid) {
        reader->base = reader->pos;
        reader->valid = reader->limit - reader->base;
        if (reader->valid > sizeof(reader->data)) reader->valid = sizeof(reader->data);
        flash_read_page(WZBZ_TABLE_PARTITION + STORAGE_HEADER_SIZE + reader->base,
                        reader->valid, reader->data);
    }
    *value = reader->data[reader->pos++ - reader->base];
    return 1;
}

static int decode_table(uint32_t offset, uint8_t *output, uint16_t output_length,
                        uint32_t *decoded_crc)
{
    byte_reader_t reader;
    uint32_t produced = 0u;
    uint32_t crc = 0xffffffffu;
    uint8_t control, value, byte;
    memset(&reader, 0, sizeof(reader));
    reader.limit = encoded_length;
    while (reader.pos < reader.limit) {
        uint32_t count;
        if (!reader_next(&reader, &control)) return 0;
        if (control < 128u) {
            count = (uint32_t)control + 1u;
            while (count--) {
                if (produced >= WZBZ_TABLE_RAW_SIZE || !reader_next(&reader, &byte)) return 0;
                if (output && produced >= offset && produced - offset < output_length)
                    output[produced - offset] = byte;
                crc = crc_step(crc, &byte, 1u);
                ++produced;
            }
        } else {
            count = (uint32_t)(control & 0x7fu) + 3u;
            if (produced + count > WZBZ_TABLE_RAW_SIZE || !reader_next(&reader, &value)) return 0;
            while (count--) {
                if (output && produced >= offset && produced - offset < output_length)
                    output[produced - offset] = value;
                crc = crc_step(crc, &value, 1u);
                ++produced;
            }
        }
    }
    if (produced != WZBZ_TABLE_RAW_SIZE) return 0;
    *decoded_crc = crc ^ 0xffffffffu;
    return 1;
}

int wzbz_storage_begin(uint32_t encoded_capacity, uint32_t raw_crc32)
{
    if (!encoded_capacity || encoded_capacity > STORAGE_PARTITION_SIZE - STORAGE_HEADER_SIZE)
        return 0;
    erase_range(WZBZ_TABLE_PARTITION, STORAGE_PARTITION_SIZE);
    stream_capacity = encoded_capacity;
    stream_written = 0u;
    stream_crc = raw_crc32;
    table_valid_cache = 0;
    stream_active = 1u;
    return 1;
}

int wzbz_storage_write(uint32_t offset, const uint8_t *data, uint16_t length)
{
    if (!stream_active || !data || !length || offset != stream_written ||
        stream_written > stream_capacity || length > stream_capacity - stream_written)
        return 0;
    flash_write_page(WZBZ_TABLE_PARTITION + STORAGE_HEADER_SIZE + offset, length,
                     (uint8_t *)data);
    stream_written += length;
    return 1;
}

int wzbz_storage_finish(void)
{
    uint8_t header[STORAGE_HEADER_SIZE];
    uint32_t decoded_crc;
    if (!stream_active || !stream_written) {
        stream_active = 0u;
        return 0;
    }
    encoded_length = stream_written;
    if (!decode_table(0u, 0, 0u, &decoded_crc) || decoded_crc != stream_crc) {
        stream_active = 0u;
        return 0;
    }
    memset(header, 0xff, sizeof(header));
    put_u32(header, TABLE_MAGIC);
    put_u32(header + 4, encoded_length);
    put_u32(header + 8, WZBZ_TABLE_RAW_SIZE);
    put_u32(header + 12, decoded_crc);
    put_u32(header + 16, crc32(header, 16u));
    flash_write_page(WZBZ_TABLE_PARTITION, sizeof(header), header);
    stream_active = 0u;
    table_valid_cache = 1;
    return 1;
}

int wzbz_storage_valid(void)
{
    uint8_t header[STORAGE_HEADER_SIZE];
    uint32_t decoded_crc;
    if (table_valid_cache >= 0) return table_valid_cache;
    flash_read_page(WZBZ_TABLE_PARTITION, sizeof(header), header);
    encoded_length = get_u32(header + 4);
    if (get_u32(header) != TABLE_MAGIC || get_u32(header + 8) != WZBZ_TABLE_RAW_SIZE ||
        get_u32(header + 16) != crc32(header, 16u) || !encoded_length ||
        encoded_length > STORAGE_PARTITION_SIZE - STORAGE_HEADER_SIZE) {
        table_valid_cache = 0;
        return 0;
    }
    table_valid_cache = decode_table(0u, 0, 0u, &decoded_crc) && decoded_crc == get_u32(header + 12);
    return table_valid_cache;
}

int wzbz_storage_read(uint32_t offset, uint8_t *data, uint16_t length)
{
    uint8_t header[STORAGE_HEADER_SIZE];
    uint32_t decoded_crc;
    if (!data || !length || offset > WZBZ_TABLE_RAW_SIZE ||
        length > WZBZ_TABLE_RAW_SIZE - offset || !wzbz_storage_valid()) return 0;
    flash_read_page(WZBZ_TABLE_PARTITION, sizeof(header), header);
    return decode_table(offset, data, length, &decoded_crc) &&
        decoded_crc == get_u32(header + 12);
}

static int settings_valid(const wzbz_settings_t *settings)
{
    uint8_t i;
    if (!settings || settings->week_start > 1u || settings->awake_trim < -500 ||
        settings->awake_trim > 500 || settings->sleep_trim == -32768) return 0;
    for (i = 0u; i < WZBZ_EVENT_COUNT; ++i) {
        const wzbz_event_date_t *event = &settings->events[i];
        if (!event->month) {
            if (event->day || event->calendar || event->kind) return 0;
        } else if (event->month > 12u || event->day < 1u || event->day > 31u ||
                   event->calendar > 1u || event->kind > 1u) return 0;
    }
    for (i = 0u; i < 6u; ++i)
        if (settings->countdown_slots[i] != 0xffu && settings->countdown_slots[i] >= WZBZ_EVENT_COUNT)
            return 0;
    return 1;
}

int wzbz_settings_save(const wzbz_settings_t *settings)
{
    uint32_t pos = 6u;
    uint8_t i;
    if (!settings_valid(settings)) return 0;
    put_u32(settings_record, SETTINGS_MAGIC);
    settings_record[4] = 2u;
    settings_record[5] = 0u;
    for (i = 0u; i < WZBZ_EVENT_COUNT; ++i) {
        settings_record[pos++] = settings->events[i].month;
        settings_record[pos++] = settings->events[i].day;
        settings_record[pos++] = settings->events[i].calendar;
        settings_record[pos++] = settings->events[i].kind;
    }
    memcpy(settings_record + pos, settings->label_bitmaps, sizeof(settings->label_bitmaps));
    pos += sizeof(settings->label_bitmaps);
    memcpy(settings_record + pos, settings->countdown_slots, sizeof(settings->countdown_slots));
    pos += sizeof(settings->countdown_slots);
    settings_record[pos++] = settings->week_start;
    settings_record[pos++] = (uint8_t)settings->temperature_offset;
    memcpy(settings_record + pos, settings->power_settings, sizeof(settings->power_settings));
    pos += sizeof(settings->power_settings);
    put_i16(settings_record + pos, settings->sleep_trim);
    pos += 2u;
    put_i16(settings_record + pos, settings->awake_trim);
    pos += 2u;
    put_u32(settings_record + pos, crc32(settings_record, pos));
    erase_range(WZBZ_SETTINGS_PARTITION, 4096u);
    flash_write_page(WZBZ_SETTINGS_PARTITION, sizeof(settings_record), settings_record);
    return 1;
}

int wzbz_settings_load(wzbz_settings_t *settings)
{
    uint32_t pos = 6u;
    uint8_t i;
    if (!settings) return 0;
    flash_read_page(WZBZ_SETTINGS_PARTITION, sizeof(settings_record), settings_record);
    if (get_u32(settings_record) != SETTINGS_MAGIC || settings_record[4] != 2u ||
        get_u32(settings_record + SETTINGS_RECORD_SIZE - 4u) !=
            crc32(settings_record, SETTINGS_RECORD_SIZE - 4u)) return 0;
    for (i = 0u; i < WZBZ_EVENT_COUNT; ++i) {
        settings->events[i].month = settings_record[pos++];
        settings->events[i].day = settings_record[pos++];
        settings->events[i].calendar = settings_record[pos++];
        settings->events[i].kind = settings_record[pos++];
    }
    memcpy(settings->label_bitmaps, settings_record + pos, sizeof(settings->label_bitmaps));
    pos += sizeof(settings->label_bitmaps);
    memcpy(settings->countdown_slots, settings_record + pos, sizeof(settings->countdown_slots));
    pos += sizeof(settings->countdown_slots);
    settings->week_start = settings_record[pos++];
    settings->temperature_offset = (int8_t)settings_record[pos++];
    memcpy(settings->power_settings, settings_record + pos, sizeof(settings->power_settings));
    pos += sizeof(settings->power_settings);
    settings->sleep_trim = get_i16(settings_record + pos);
    pos += 2u;
    settings->awake_trim = get_i16(settings_record + pos);
    return settings_valid(settings);
}
