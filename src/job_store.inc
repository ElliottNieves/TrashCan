// The caller includes this after declaring s_job_ls and its handle.
// A published context is immutable until replaced. Pool exhaustion uses
// the original stack context and copies the completed LS under the lock.
#include <windows.h>
// Windows initializes the executable TLS block on every thread start.
// Most async tasks never read an LS snapshot or check a lifted loop.
// Allocate these large buffers only for actual users. Each gets its own
// FLS key so the image bytes, snapshot and control cannot overwrite one
// another. Windows invokes the cleanup when a thread/fiber exits.
#include "grid_reset.h"
typedef struct {
    spu_context ctx;
    unsigned busy, full, period, uses, checked, resets, clear_end, wide, wide_resets, no_wide;
    unsigned limit, no_trim;
    uint64_t saved, trimmed;
} tp_grid_scratch;
__declspec(thread) int tp_grid_state;
enum { TP_STAGE_INPUT_BYTES=24*1024, TP_STAGE_CHECK_KEY=4, TP_SCRATCH_KEYS=5 };
enum { TP_IMAGE_HEADER=2*sizeof(uint64_t), TP_STORE_ALIGN=64 };
static INIT_ONCE tp_once[TP_SCRATCH_KEYS]={0};
static DWORD tp_scratch_keys[TP_SCRATCH_KEYS];
static VOID CALLBACK tp_release_scratch(PVOID p){
    if(p)HeapFree(GetProcessHeap(),0,p);
}
static BOOL CALLBACK tp_init_scratch(PINIT_ONCE once,PVOID param,PVOID *ctx){
    (void)once;(void)ctx;
    DWORD *key=(DWORD*)param;
    *key=FlsAlloc(tp_release_scratch);
    return *key!=FLS_OUT_OF_INDEXES;
}
void *tp_scratch(unsigned slot) {
    static const size_t lengths[TP_SCRATCH_KEYS]={SPU_LS_SIZE,sizeof(spu_context),
        81408+TP_IMAGE_HEADER+TP_STORE_ALIGN-1,sizeof(tp_grid_scratch),TP_STAGE_INPUT_BYTES};
    if(slot>=TP_SCRATCH_KEYS || !InitOnceExecuteOnce(&tp_once[slot],tp_init_scratch,&tp_scratch_keys[slot],NULL))return NULL;
    DWORD key=tp_scratch_keys[slot];
    void *p=FlsGetValue(key);
    if(!p){
        p=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,lengths[slot]);
        if(p && !FlsSetValue(key,p)){tp_release_scratch(p);return NULL;}
    }
    // The FLS destructor always receives the original HeapAlloc pointer.
    // Align the 81,408 image bytes after the cache's two uint64_t fields.
    if(p && slot==2){
        uintptr_t misalignment=((uintptr_t)p+TP_IMAGE_HEADER)&(TP_STORE_ALIGN-1);
        if(misalignment)return (uint8_t*)p+(TP_STORE_ALIGN-misalignment);
    }
    return p;
}
enum { TP_STORE_SLOTS=24 };
static SRWLOCK tp_store_lock=SRWLOCK_INIT;
// Array alignment alone leaves alternating local stores 16 mod 32. Pad
// each slot, keeping the actual runtime context layout and size intact.
typedef struct { __declspec(align(64)) spu_context ctx; } tp_store_slot;
_Static_assert(sizeof(tp_store_slot)%TP_STORE_ALIGN==0 &&
               offsetof(spu_context,ls_store)%TP_STORE_ALIGN==0,"SPU store alignment");
static tp_store_slot tp_stores[TP_STORE_SLOTS];
static unsigned tp_busy;
static int tp_visible=-1;
// Alternate between two local slots if the preceding result is still
// published. Avoid migrating a 256 KiB buffer across the chain threads.
static __declspec(thread) int tp_hint=-1;
static unsigned tp_next_pair;
static int tp_acquire_store(void) {
    int slot=-1;
    AcquireSRWLockExclusive(&tp_store_lock);
    if(tp_hint<0)tp_hint=(int)(2*(tp_next_pair++%(TP_STORE_SLOTS/2)));
    for(int i=0;i<TP_STORE_SLOTS;i++) {
        int k=((tp_hint&~1)+i)%TP_STORE_SLOTS;
        if(i<2)k^=tp_hint&1;
        if(!(tp_busy & (1u<<k))) {
            tp_busy|=1u<<k;
            slot=k;
            break;
        }
    }
    ReleaseSRWLockExclusive(&tp_store_lock);
    return slot;
}
static void tp_publish_store(int slot,const uint8_t *ls) {
    AcquireSRWLockExclusive(&tp_store_lock);
    if(tp_visible>=0)tp_busy&=~(1u<<tp_visible);
    if(slot<0)memcpy(s_job_ls,ls,SPU_LS_SIZE);
    else if((tp_hint&~1)==(slot&~1))tp_hint=slot;
    tp_visible=slot;
    s_job_ls_valid=1;
    ReleaseSRWLockExclusive(&tp_store_lock);
}
// As in spu_context_init(ctx,0), except that the very next operation
// supplies the first n bytes from the job image. No uninitialized bytes
// are visible to the job, diagnostics or guest snapshot.
static void tp_reset_for_image(spu_context *ctx,size_t n) {
    size_t after=offsetof(spu_context,ls_store)+n;
    memset(ctx,0,offsetof(spu_context,ls_store));
    memset((unsigned char*)ctx+after,0,sizeof(*ctx)-after);
    ctx->ls=ctx->ls_store;
    ctx->status=SPU_STATUS_STOPPED;
}
static void tp_reset_grid(tp_grid_scratch *s, unsigned n) {
    spu_context *ctx=&s->ctx;
    s->clear_end=0;
    if(s->full || n>TP_GRID_LOW) {
        tp_reset_for_image(ctx,n);
        ++s->resets;
        return;
    }
    memset(ctx,0,offsetof(spu_context,ls_store));
    // A private grid job has no cache buffers. Its input list is packed
    // starting at the next 1 KiB boundary. It overwrites each byte there
    // except alignment padding. Clear the remaining tail after the list.
    unsigned first=(n+1023u)&~1023u;
    memset(ctx->ls_store+n,0,first-n);
    // New scratch is HEAP_ZERO_MEMORY. After a checked job, only the
    // previous high-water range, descriptor and context can be nonzero.
    s->clear_end=s->limit;
    if(!s->clear_end)s->clear_end=TP_GRID_LOW;
    s->wide_resets+=s->wide;
    size_t tail=offsetof(spu_context,ls_store)+TP_GRID_TAIL;
    memset((uint8_t*)ctx+tail,0,sizeof(*ctx)-tail);
    ctx->ls=ctx->ls_store;
    ctx->status=SPU_STATUS_STOPPED;
    if(s->period && s->uses%s->period==0) {
        static const uint8_t zeros[TP_GRID_TAIL]={0};
        if(memcmp(ctx->ls+s->clear_end,zeros,TP_GRID_TAIL-s->clear_end)) {
            fprintf(stderr,"[grid] mismatch in reused SPU workspace\n");
            tp_reset_for_image(ctx,n);
        } else ++s->checked;
    }
}
static inline void tp_grid_input_pad(uint8_t *ls,unsigned end){
    unsigned gap=(0u-end)&15u;
    if(gap)memset(ls+end,0,gap);
}
static inline void tp_finish_grid_input(tp_grid_scratch *s,unsigned first,unsigned end){
    if(s->clear_end){
        const unsigned stop=end<s->clear_end?end:s->clear_end;
        if(stop<s->clear_end)memset(s->ctx.ls_store+stop,0,s->clear_end-stop);
        // A larger incoming job can overwrite the entire old dirty area.
        if(stop>first)s->saved+=stop-first;
        const unsigned prior=s->wide?TP_GRID_WIDE:TP_GRID_LOW;
        const unsigned last=end>s->clear_end?end:s->clear_end;
        if(last<prior)s->trimmed+=prior-last;
        s->clear_end=0;
    }
}
static tp_grid_scratch *tp_begin_grid(unsigned n, unsigned cache) {
    static __declspec(thread) int enabled=-1;
    if(enabled<0)enabled=getenv("TP_GRID_REUSE")!=NULL;
    if(!enabled || cache || n>TP_GRID_LOW)return NULL;
    tp_grid_scratch *s=tp_scratch(3);
    if(!s || s->busy)return NULL;
    if(!s->uses) {
        const char *freq=getenv("TP_COMPARE_LISTS");
        s->period=freq?(unsigned)atoi(freq):0;
        s->no_wide=getenv("TP_LEGACY_GRID_RESET")!=NULL;
        s->no_trim=getenv("TP_LEGACY_GRID_CLEAR")!=NULL;
    }
    s->busy=1;
    tp_reset_grid(s,n);
    tp_grid_state=TP_UNSEEN;
    return s;
}
static void tp_end_grid(tp_grid_scratch *s,unsigned io_end,unsigned regions) {
    // io_end includes the full image, padding and packed DMA inputs.
    // regions covers the declared output, scratch and stack even if no
    // instrumented write was observed there. Preserve the full fallback
    // for DMA, unknown jobs, and stores outside the certified workspace.
    unsigned limit=io_end>regions?io_end:regions;
    if(tp_grid_state>0 && (unsigned)tp_grid_state>limit)limit=(unsigned)tp_grid_state;
    s->full=tp_grid_state<TP_TRACKED || limit>TP_GRID_WIDE || (s->no_wide && limit>TP_GRID_LOW);
    s->wide=!s->full && limit>TP_GRID_LOW;
    // Include the complete final line even for unaligned DMA extents.
    if(s->full)s->limit=0;
    else if(s->no_trim)s->limit=s->wide?TP_GRID_WIDE:TP_GRID_LOW;
    else s->limit=(limit+63u)&~63u;
    s->busy=0;
    ++s->uses;
    if(s->uses>=1024 && !(s->uses&(s->uses-1)))
        fprintf(stderr,"[tp-reuse] tid=%lu jobs=%u full=%u checked=%u wide=%u input_bytes=%llu clear_bytes_avoided=%llu\n",
                GetCurrentThreadId(),s->uses,s->resets,s->checked,s->wide_resets,(unsigned long long)s->saved,(unsigned long long)s->trimmed);
}
static const uint8_t* tp_read_store(uint32_t handle) {
    // Return a stable copy to lv2 even if a different worker finishes
    // while the syscall is extracting the requested bytes.
    if(!handle)return NULL;
    uint8_t *snapshot=tp_scratch(0);
    if(!snapshot)return NULL;
    AcquireSRWLockShared(&tp_store_lock);
    int valid=s_job_ls_valid && handle==(uint32_t)InterlockedCompareExchange(
        (volatile LONG*)&g_spurs_job_ls_handle,0,0);
    if(valid)memcpy(snapshot,tp_visible<0?s_job_ls:tp_stores[tp_visible].ctx.ls,SPU_LS_SIZE);
    ReleaseSRWLockShared(&tp_store_lock);
    return valid?snapshot:NULL;
}
