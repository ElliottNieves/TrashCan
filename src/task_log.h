#pragma once
#include <stdlib.h>

/* Routine SPURS and decompression notifications serialize on log streams.
 * Keep them for offline task-order diagnostics.
 * The launcher sets the option before process creation. */
static inline int tp_write_task_log(void) {
#ifdef __cplusplus
    static thread_local int enabled = -1;
#else
    static _Thread_local int enabled = -1;
#endif
    if (enabled < 0) {
        const char *quiet = getenv("TP_QUIET_TASKS");
        enabled = !(quiet && quiet[0] == '1' && !quiet[1]);
    }
    return enabled;
}
