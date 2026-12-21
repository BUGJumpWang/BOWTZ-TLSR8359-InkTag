#include "inktag_display_completion.h"

void inktag_display_completion_arm(inktag_display_completion_t *state,
                                   uint8_t opcode,
                                   uint8_t transaction_id,
                                   uint8_t wait_for_start)
{
    if (state == 0) return;
    state->active = 1u;
    state->started = wait_for_start ? 0u : 1u;
    state->opcode = opcode;
    state->transaction_id = transaction_id;
}

uint8_t inktag_display_completion_poll(inktag_display_completion_t *state,
                                       uint8_t panel_busy)
{
    if (state == 0 || !state->active) return 0u;
    if (panel_busy) state->started = 1u;
    if (!state->started || panel_busy) return 0u;
    state->active = 0u;
    state->started = 0u;
    return 1u;
}

uint8_t inktag_display_completion_active(
    const inktag_display_completion_t *state)
{
    return (uint8_t)(state != 0 && state->active);
}

void inktag_display_completion_reset(inktag_display_completion_t *state)
{
    if (state == 0) return;
    state->active = 0u;
    state->started = 0u;
    state->opcode = 0u;
    state->transaction_id = 0u;
}
