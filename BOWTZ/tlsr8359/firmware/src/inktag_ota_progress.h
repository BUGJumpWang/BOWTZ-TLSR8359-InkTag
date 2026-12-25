#pragma once
#include <stdint.h>

#define INKTAG_OTA_DATA_BYTES 16u
#define INKTAG_OTA_HEADER_CAPTURE_BYTES 32u

typedef struct {
    uint32_t received_bytes;
    uint32_t total_bytes;
    uint32_t max_bytes;
    uint16_t next_packet_index;
    uint8_t active;
    uint8_t total_known;
    uint8_t header[INKTAG_OTA_HEADER_CAPTURE_BYTES];
} inktag_ota_progress_t;

void inktag_ota_progress_begin(inktag_ota_progress_t *progress, uint32_t max_bytes);
uint8_t inktag_ota_progress_accept(inktag_ota_progress_t *progress,
                                   uint16_t packet_index,
                                   const uint8_t *data,
                                   uint8_t data_length);
uint8_t inktag_ota_progress_percent(const inktag_ota_progress_t *progress);
