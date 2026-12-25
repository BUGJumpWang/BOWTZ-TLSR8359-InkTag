#include "inktag_ota_progress.h"

void inktag_ota_progress_begin(inktag_ota_progress_t *progress, uint32_t max_bytes)
{
    uint8_t i;
    if (!progress) return;
    progress->received_bytes=0u;
    progress->total_bytes=0u;
    progress->max_bytes=max_bytes;
    progress->next_packet_index=0u;
    progress->active=1u;
    progress->total_known=0u;
    for (i=0u;i<INKTAG_OTA_HEADER_CAPTURE_BYTES;++i) progress->header[i]=0u;
}

uint8_t inktag_ota_progress_accept(inktag_ota_progress_t *progress,
                                   uint16_t packet_index,
                                   const uint8_t *data,
                                   uint8_t data_length)
{
    uint32_t offset,declared,total;
    uint8_t i;
    if (!progress || !progress->active || !data ||
        data_length!=INKTAG_OTA_DATA_BYTES ||
        packet_index!=progress->next_packet_index) return 0u;
    offset=(uint32_t)packet_index*INKTAG_OTA_DATA_BYTES;
    for (i=0u;i<data_length;++i)
        if (offset+i<INKTAG_OTA_HEADER_CAPTURE_BYTES) progress->header[offset+i]=data[i];
    progress->received_bytes+=INKTAG_OTA_DATA_BYTES;
    if (progress->received_bytes>progress->max_bytes) {
        progress->received_bytes=progress->max_bytes;
        progress->active=0u;
        return 1u;
    }
    ++progress->next_packet_index;
    if (!progress->total_known && progress->next_packet_index*INKTAG_OTA_DATA_BYTES>=INKTAG_OTA_HEADER_CAPTURE_BYTES &&
        progress->header[8]=='K' && progress->header[9]=='N' &&
        progress->header[10]=='L' && progress->header[11]=='T') {
        declared=(uint32_t)progress->header[0x18]|((uint32_t)progress->header[0x19]<<8)|
                 ((uint32_t)progress->header[0x1a]<<16)|((uint32_t)progress->header[0x1b]<<24);
        total=declared+4u;
        if (declared>=INKTAG_OTA_HEADER_CAPTURE_BYTES-4u && total>=INKTAG_OTA_HEADER_CAPTURE_BYTES &&
            total<=progress->max_bytes) {
            progress->total_bytes=total;
            progress->total_known=1u;
        }
    }
    if (progress->total_known && progress->received_bytes>progress->total_bytes)
        progress->received_bytes=progress->total_bytes;
    return 1u;
}

uint8_t inktag_ota_progress_percent(const inktag_ota_progress_t *progress)
{
    uint32_t value;
    if (!progress || !progress->total_known || !progress->total_bytes) return 0u;
    value=(progress->received_bytes*100u)/progress->total_bytes;
    if (value>100u) value=100u;
    return (uint8_t)value;
}
