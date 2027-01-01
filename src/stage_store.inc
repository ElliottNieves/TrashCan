#include "stage_image.h"
#ifdef TP_SSE_STORE
#define tp_hk_image_equal tp_stage_equal
#else
#include "hk_setup_image.h"
#endif
#include "hk_setup_unregister.h"
#include "stage_placement.h"
_Static_assert(offsetof(tp_worker_cache,data)==TP_IMAGE_HEADER &&
               sizeof(tp_worker_cache)==81408+TP_IMAGE_HEADER,"worker cache layout");
enum {
    TP_STAGE_IMAGE_BYTES=81408u,
    TP_STAGE_INPUT=(TP_STAGE_IMAGE_BYTES+1023u)&~1023u,
    TP_STAGE_INPUT_END=TP_STAGE_INPUT+TP_STAGE_INPUT_BYTES
};
_Static_assert(TP_STAGE_INPUT_END<=SPU_LS_SIZE && TP_STAGE_INPUT_END%2048==0,
               "prepared input region");
typedef struct { unsigned deferred; uint8_t *check; } tp_stage_input;
static __declspec(thread) int tp_clear_mode=-1;
static __declspec(thread) unsigned tp_clear_checked;

// Only the caller-owned static slot returned by tp_prepare_store is
// eligible. The full 256 KiB remains visible after publication. Never
// read an uninitialized fallback context or infer cleanliness by range.
__attribute__((target("sse4.1")))
static inline void tp_sse_clear_tail(uint8_t *tail,unsigned size){
    // A dirty first vector proves the entire block needs clearing.
    // Coalesce those runs, but inspect every byte of any block that
    // starts with zeros. No addresses are assumed to stay untouched.
    enum { block=1024 };
    unsigned pos=0;
    for(;pos+block<=size;pos+=block){
        __m128i first=_mm_loadu_si128((const __m128i_u*)(tail+pos));
        if(!_mm_testz_si128(first,first)){
            unsigned start=pos;
            while(pos+2*block<=size){
                __m128i next=_mm_loadu_si128((const __m128i_u*)(tail+pos+block));
                if(_mm_testz_si128(next,next))break;
                pos+=block;
            }
            memset(tail+start,0,pos-start+block);
            continue;
        }
        __m128i bits[4]={0};
        for(unsigned j=0;j<block;j+=64)
            for(unsigned k=0;k<4;k++)
                bits[k]=_mm_or_si128(bits[k],
                    _mm_loadu_si128((const __m128i_u*)(tail+pos+j+16*k)));
        const __m128i seen=_mm_or_si128(_mm_or_si128(bits[0],bits[1]),
                                         _mm_or_si128(bits[2],bits[3]));
        if(!_mm_testz_si128(seen,seen))memset(tail+pos,0,block);
    }
    if(pos<size)memset(tail+pos,0,size-pos);
}
#ifdef TP_SSE_STORE
#define tp_clear_stage_tail tp_sse_clear_tail
#else
__attribute__((target("avx2")))
static void tp_clear_stage_tail(uint8_t *tail,unsigned size){
    unsigned pos=0;
    for(;pos+2048<=size;pos+=2048){
        __m256i bits[4]={0};
        for(unsigned j=0;j<2048;j+=128)
            for(unsigned k=0;k<4;k++)
                bits[k]=_mm256_or_si256(bits[k],
                    _mm256_loadu_si256((const __m256i_u*)(tail+pos+j+32*k)));
        const __m256i seen=_mm256_or_si256(_mm256_or_si256(bits[0],bits[1]),
                                            _mm256_or_si256(bits[2],bits[3]));
        if(!_mm256_testz_si256(seen,seen))memset(tail+pos,0,2048);
    }
    if(pos<size)memset(tail+pos,0,size-pos);
}
#endif
static void tp_clear_pass(void){
    ++tp_clear_checked;
    if(!(tp_clear_checked & (tp_clear_checked-1)))
        fprintf(stderr,"[tp-clear] checked=%u\n",tp_clear_checked);
}
static tp_stage_input tp_reset_prepared(spu_context *ctx,unsigned n_cache,int water){
    tp_stage_input input={0};
    if(tp_clear_mode<0){
        const char *s=getenv("TP_STAGE_CLEAR");
        tp_clear_mode=s && !strcmp(s,"2")?2:s && !strcmp(s,"1")?1:0;
    }
    if(!tp_clear_mode){tp_reset_for_image(ctx,TP_STAGE_IMAGE_BYTES);return input;}
    // Only the ordinary, packed input loop with no preceding cache DMA
    // can defer any bytes. Its source is guest memory, never this LS.
    // The window bounds savings, not the number or size of actual copies.
    input.deferred=!n_cache && !water;
    if(input.deferred && tp_clear_mode==2){
        input.check=tp_scratch(TP_STAGE_CHECK_KEY);
        if(input.check)memset(input.check,0,TP_STAGE_INPUT_BYTES);
        else input.deferred=0; // retain the full verification on allocation failure
    }
    memset(ctx,0,offsetof(spu_context,ls_store));
    const unsigned first=input.deferred?TP_STAGE_INPUT_END:TP_STAGE_IMAGE_BYTES;
    if(input.deferred)
        memset(ctx->ls_store+TP_STAGE_IMAGE_BYTES,0,TP_STAGE_INPUT-TP_STAGE_IMAGE_BYTES);
#ifdef TP_CPU_DISPATCH
    if(!tp_fast_cpu)tp_sse_clear_tail(ctx->ls_store+first,SPU_LS_SIZE-first);
    else
#endif
    tp_clear_stage_tail(ctx->ls_store+first,SPU_LS_SIZE-first);
    const size_t end=offsetof(spu_context,ls_store)+SPU_LS_SIZE;
    memset((uint8_t*)ctx+end,0,sizeof(*ctx)-end);
    ctx->ls=ctx->ls_store;
    ctx->status=SPU_STATUS_STOPPED;
    if(tp_clear_mode==2){
        // Check all 180,736 tail bytes. For a deferred reset the only
        // unchecked part here is compared after the last input copy.
        static const uint8_t zeros[SPU_LS_SIZE-TP_STAGE_IMAGE_BYTES]={0};
        if(memcmp(ctx->ls_store+first,zeros,SPU_LS_SIZE-first) ||
           (input.deferred && memcmp(ctx->ls_store+TP_STAGE_IMAGE_BYTES,zeros,
                                     TP_STAGE_INPUT-TP_STAGE_IMAGE_BYTES))){
            fprintf(stderr,"[grid] mismatch in prepared worker reset\n");
            tp_clear_mode=0;
            tp_reset_for_image(ctx,TP_STAGE_IMAGE_BYTES);
            return (tp_stage_input){0};
        }else if(!input.deferred)tp_clear_pass();
    }
    return input;
}
// Called only for completed transfers. Capture their actual bytes rather
// than re-reading a mutable descriptor or guest source for verification.
static inline void tp_stage_record_input(uint8_t *check,const uint8_t *ls,
                                         unsigned start,unsigned size){
    if(start>=TP_STAGE_INPUT_END)return;
    unsigned room=TP_STAGE_INPUT_END-start;
    memcpy(check+(start-TP_STAGE_INPUT),ls+start,size<room?size:room);
}
static inline void tp_finish_stage_input(tp_stage_input input,uint8_t *ls,unsigned end){
    // All completed transfers start at the last aligned end, and their
    // 16-byte pads are cleared in the loop. A skipped or rejected transfer
    // never advances end. The suffix was already reset before the loop.
    if(end<TP_STAGE_INPUT_END)memset(ls+end,0,TP_STAGE_INPUT_END-end);
    if(input.check){
        if(memcmp(ls+TP_STAGE_INPUT,input.check,TP_STAGE_INPUT_BYTES)){
            fprintf(stderr,"[grid] mismatch in prepared worker input reset\n");
            tp_clear_mode=0;
            memcpy(ls+TP_STAGE_INPUT,input.check,TP_STAGE_INPUT_BYTES);
        }else tp_clear_pass();
    }
}
void tp_drop_prepared(int slot){
    if(slot<0)return;
    AcquireSRWLockExclusive(&tp_store_lock);
    tp_busy&=~(1u<<slot);
    ReleaseSRWLockExclusive(&tp_store_lock);
}
int tp_prepare_store(const uint8_t *image,unsigned size){
    static __declspec(thread) int enabled=-1;
    static __declspec(thread) unsigned every,count,checked;
    if(tp_private_job || size!=81408 || !vm_base || image!=vm_base+0x664d80)return -1;
    if(enabled<0){
        enabled=getenv("TP_LOCAL_MFC")!=NULL && !getenv("TP_UNFUSED_IMAGE");
        const char *s=getenv("TP_COMPARE_LISTS");
        every=s?(unsigned)atoi(s):0;
    }
    if(!enabled)return -1;
    const tp_worker_cache *known=(const tp_worker_cache*)tp_scratch(2);
    if(!known || !known->valid || known->id!=0xA4084A2A2EE2BFB4ull)return -1;
    int slot=tp_acquire_store();
    if(slot<0)return -1;
    uint8_t *dst=tp_stores[slot].ctx.ls_store;
    int matched;
#ifdef TP_CPU_DISPATCH
    if(!tp_fast_cpu)matched=tp_sse_image(dst,image,known->data);
    else
#endif
    matched=tp_hk_image_equal(dst,image,known->data);
    if(!matched){
        tp_drop_prepared(slot);
        return -1;
    }
    ++count;
    if(count==32768)tp_stage_placement();
    if(every && (count==1 || count%every==0)){
        if(memcmp(dst,image,size) || memcmp(dst,known->data,size)){
            fprintf(stderr,"[grid] mismatch in preloaded 664d80 worker image\n");
            enabled=0;
            tp_drop_prepared(slot);
            return -1;
        }
        ++checked;
    }
    if(!(count&(count-1)))fprintf(stderr,"[tp-image] thread=%lu staged=%u checked=%u\n",GetCurrentThreadId(),count,checked);
    return slot;
}
