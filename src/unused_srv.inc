#include "unused_srv.h"
static struct {
    int enabled;
    u8 removable[MAX_PSOS];
    u64 matched, t1, t3;
} tp_unused;

static void tp_unused_begin(void)
{
    memset(&tp_unused, 0, sizeof(tp_unused));
    tp_unused.enabled = !tp_draw_reference && !getenv("TP_LEGACY_UNUSED_SRV");
    fprintf(stderr, "[tp-unused-srv] enabled=%d\n", tp_unused.enabled);
}

static void tp_unused_build(u32 index, const char *source, u32 length)
{
    if (!tp_unused.enabled || index >= MAX_PSOS) return;
    tp_unused.removable[index] = (u8)tp_unused_source(source, length);
    if (tp_unused.removable[index]) ++tp_unused.matched;
}
