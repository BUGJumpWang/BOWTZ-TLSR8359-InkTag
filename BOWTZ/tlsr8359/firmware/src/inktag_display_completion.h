#pragma once
#include <stdint.h>

typedef struct {
    uint8_t active;
    uint8_t started;
    uint8_t opcode;
    uint8_t transaction_id;
} inktag_display_completion_t;

/* wait_for_start is used by CLOCK: the app loop renders after the command.
 * CLEAR is already started when armed. */
void inktag_display_completion_arm(inktag_display_completion_t *state,
                                   uint8_t opcode,
                                   uint8_t transaction_id,
                                   uint8_t wait_for_start);
uint8_t inktag_display_completion_poll(inktag_display_completion_t *state,
                                       uint8_t panel_busy);
uint8_t inktag_display_completion_active(
    const inktag_display_completion_t *state);
void inktag_display_completion_reset(inktag_display_completion_t *state);
