/* C-only diagnostic hook in the generated GCM source. No timing APIs,
 * reads of guest memory, synthetic completions or added polling loops. */
#include "gate_patch.h"
#include <stdlib.h>
#include <string.h>
static tp_gp_state tp_gp;
static int tp_gp_flag(const char *key){
    const char *v=getenv(key);
    return v && !strcmp(v,"1");
}
static inline int tp_gp_mode(void){
    static __declspec(thread) int enabled=-1;
    if(enabled<0){
        enabled=tp_gp_flag("TP_GATE_PATCH") && tp_gp_flag("TP_GRID_BENCH") &&
                tp_gp_flag("TP_REPLAY_PAD") && !getenv("TP_INTERACTIVE") &&
                !getenv("TP_PATCH_WAKE") && !getenv("TP_TAIL_WAKE") &&
                !getenv("TP_GATE_WAKE");
    }
    return enabled;
}
void tp_gate_patch_poll(void){
    static __declspec(thread) tp_gp_budget b;
    static __declspec(thread) int logged;
    if(!tp_gp_mode())return;
    const u32 serial=cellGcm_flip_request_count();
    const u32 watch=atomic_load_explicit(&tp_park_ea,memory_order_acquire);
    const u32 ea=tp_gp_poll(&tp_gp,&b,serial,watch);
    if(!ea || ea!=atomic_load_explicit(&tp_park_ea,memory_order_acquire))return;
    int64_t t=tp_stamp();
    gcm_walker_wake();
    if(t)tp_record(t,75,ea,serial,b.attempts);
    if(!logged){
        logged=1;
        fprintf(stderr,"[tp-gate-patch] covered idle command, spacing=%u max=%u\n",
                (unsigned)TP_GP_SPACING,(unsigned)TP_GP_MAX_HINTS);
    }
}
