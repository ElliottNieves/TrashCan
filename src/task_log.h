#pragma once
#include <stdlib.h>

/* Two high-rate, successful SPURS notifications write to the same C stream
 * from different threads. Keep them for offline task-order diagnostics.
 * The launcher sets the option before process creation. */
static inline int tp_write_task_log(void) {
    static _Thread_local int enabled = -1;
    if (enabled < 0) {
        const char *quiet = getenv("TP_QUIET_TASKS");
        enabled = !(quiet && quiet[0] == '1' && !quiet[1]);
    }
    return enabled;
}
