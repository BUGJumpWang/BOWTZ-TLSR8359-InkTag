#include "inktag_display_completion.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    inktag_display_completion_t state = {0u, 0u, 0u, 0u};

    /* CLOCK: wait until the deferred refresh starts, then BUSY falls. */
    inktag_display_completion_arm(&state, 0x09u, 0x31u, 1u);
    assert(inktag_display_completion_active(&state));
    assert(!inktag_display_completion_poll(&state, 0u));
    assert(!inktag_display_completion_poll(&state, 1u));
    assert(inktag_display_completion_active(&state));
    assert(inktag_display_completion_poll(&state, 0u));
    assert(!inktag_display_completion_active(&state));
    assert(state.opcode == 0x09u && state.transaction_id == 0x31u);

    /* CLEAR: it is already started when armed and completes after BUSY falls. */
    inktag_display_completion_arm(&state, 0x09u, 0x32u, 0u);
    assert(!inktag_display_completion_poll(&state, 1u));
    assert(inktag_display_completion_poll(&state, 0u));
    assert(state.opcode == 0x09u && state.transaction_id == 0x32u);

    /* DIRECT_IMAGE: mode-only switch completes immediately when idle. */
    inktag_display_completion_arm(&state, 0x09u, 0x33u, 0u);
    assert(inktag_display_completion_poll(&state, 0u));

    inktag_display_completion_arm(&state, 0x09u, 0x34u, 1u);
    inktag_display_completion_reset(&state);
    assert(!inktag_display_completion_active(&state));
    assert(!inktag_display_completion_poll(&state, 1u));

    puts("BOWTZ display completion tests: PASS");
    return 0;
}
