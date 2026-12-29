/* Support code for the Windows-only, isolated upstream MFC fixtures.
 * The real GETL, stall/resume, engine registry and cleanup bodies are
 * compiled in this translation unit. No guest code executes. */
#define SPU_TLS __declspec(thread)
#include "tp_dma.h"

/* Do not recycle a freed registry node within a run. Stale TLS use then
 * hits PAGE_NOACCESS even if the heap would have reused the allocation.
 * Both calls run inside the registry's exclusive SRW lock. */
static void *pages[512];
static size_t allocated, retired;
static void *guard_new(size_t size) {
    if (allocated >= sizeof(pages)/sizeof(*pages)) abort();
    void *p = VirtualAlloc(NULL, size, MEM_RESERVE|MEM_COMMIT, PAGE_READWRITE);
    if (!p) abort();
    pages[allocated++] = p;
    return p;
}
static void guard_retire(void *p) {
    DWORD old;
    if (!VirtualProtect(p, 1, PAGE_NOACCESS, &old) || old != PAGE_READWRITE) abort();
    ++retired;
}
static inline int spu_run_with_halt(void (*entry)(spu_context *), spu_context *ctx) {
    entry(ctx); /* Only the upstream transient test and private grid check. */
    return 0;
}

#define malloc guard_new
#define free guard_retire
#include "registry.inc"
#undef malloc
#undef free
_Static_assert(sizeof(spu_mfc_slot) <= 4096, "Extend the inaccessible page range for a larger slot");

/* Route the two exercised writes straight to the real private engine, as
 * tp_channels.c does after eliminating the reservation command family. */
void spu_wrch(spu_context *ctx, uint32_t ch, u128 v) {
    if (ch != MFC_Cmd && ch != MFC_WrListStallAck) abort();
    if (ch == MFC_Cmd && v._u32[0] != MFC_GETL_CMD) abort();
    mfc_channel_write(mfc_for(ctx), ctx, ch, v._u32[0]);
}

/* No unrelated runtime systems, PUTs or reservation operations belong in
 * this fixture. Unexpected visits to a write path fail the test. */
uint8_t g_vm_page_bitmap[65536 / 8];
SPU_THREAD_LOCAL volatile unsigned g_wws_batch_gets;
SPU_TLS tp_water_sample *tp_water_current;
SPU_TLS uint32_t tp_dispatch_bin;
int g_cri_video_dma;
int g_spu_ls_watch_n; /* The fixture's spu_ls_watch_list always returns zero lines. */
void (*g_spu_put_hook)(uint32_t,uint32_t);
void * volatile g_sn_defer_ctx;
volatile unsigned g_sn_defer;
unsigned spu_sn_defer_ticks(void) { return 0; }
unsigned *spu_ls_watch_list(int *count) { *count = 0; return NULL; }
void spu_ch_wake(spu_context *ctx) { }
void spu_coh_unregister(spu_context *ctx) { }
void spu_overlay_note_get(spu_context *ctx, uint32_t a, const uint8_t *v, uint32_t n) { }
void spu_halt(spu_context *ctx) { abort(); }
spu_context *spu_thread_ls_peer(const spu_context *ctx, uint32_t n) { abort(); }
void spu_lockline_lock(void) { abort(); }
void spu_lockline_unlock(void) { abort(); }
void spu_coh_notify_write_except(uint32_t a,const void *p) { abort(); }
int spu_coh_is_reserved(uint32_t a) { abort(); }
void spu_lockguard_check(spu_context *ctx, uint32_t a, const uint8_t *v, uint32_t n, const char *s) { abort(); }
long long tp_port_put_begin(void) { abort(); }
void tp_port_put_done(long long t, uint32_t a, uint32_t size, const uint8_t *v, unsigned i, unsigned p) { abort(); }
void tp_copy_unreserved(uint8_t *a, const uint8_t *b, uint32_t c, uint32_t d) { abort(); }

/* An unrelated owner retiring invalidates even a live cached pointer.
 * The next read locks once, borrows the same live engine and only then
 * can subsequent reads hit again. Also exercise the project's private,
 * nestable grid engine which must take precedence over the cached owner. */
static spu_context *inner;
static mfc_engine *outer_private, *saved_registry;
static void inner_probe(spu_context *ctx) {
    mfc_engine *m = mfc_for(ctx);
    if (m == outer_private || m == saved_registry || m->queue_count || m->tag_completed != UINT32_MAX) abort();
    m->tag_completed = 0;
    if (mfc_for(ctx) != m) abort();
}
static void outer_probe(spu_context *ctx) {
    outer_private = mfc_for(ctx);
    if (outer_private == saved_registry || outer_private->queue_count ||
        outer_private->tag_completed != UINT32_MAX) abort();
    outer_private->tag_completed = 123;
    tp_run_grid_job(inner_probe, inner);
    if (mfc_for(ctx) != outer_private || outer_private->tag_completed != 123) abort();
}
static void check_additional(void) {
    spu_context *c = calloc(2, sizeof(*c));
    if (!c) abort();
    inner = c+1;
    (void)mfc_for(inner);
    saved_registry = mfc_for(c);
    saved_registry->tag_completed = 0xabcd;
    spu_mfc_release(inner);
    atomic_store(&cache_fixture_reads, 0);
    if (mfc_for(c) != saved_registry || mfc_for(c) != saved_registry) abort();
    if (atomic_load(&cache_fixture_reads) != (spu_mfc_cache_enabled() ? 1u : 2u)) abort();
    tp_run_grid_job(outer_probe, c);
    if (tp_active_grid_ctx || tp_active_grid_engine || mfc_for(c) != saved_registry ||
        saved_registry->tag_completed != 0xabcd || !s_mfc_slots || s_mfc_slots->next) abort();
    spu_mfc_release(c);
    free(c);
    if (s_mfc_slots) abort();
}
