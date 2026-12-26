#pragma once
#include <stdint.h>

typedef struct {
    uint32_t received_bytes;
    uint32_t total_bytes;
    uint16_t session;
    uint8_t total_known;
    uint8_t active;
} inktag_ota_ui_progress_t;

void inktag_ota_ui_status(uint8_t out[20]);
uint8_t bowtz_ota_notify_status(uint8_t token);
void inktag_ota_ui_begin(void);
void inktag_ota_ui_recovery_start(void);
void inktag_ota_ui_result(int result);
int inktag_ota_ui_write(void *packet);
uint8_t inktag_ota_ui_process(uint8_t ota_active);
void inktag_ota_ui_snapshot(inktag_ota_ui_progress_t *snapshot);
uint8_t inktag_ota_ui_failure_pending(void);
void inktag_ota_ui_failure_ack(void);
