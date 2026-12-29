#pragma once
// Only for the unpublished, initialized static slot after successful acquire.
// The immutable cache belongs to this fiber, independent of guest memory and
// the destination. Read each guest vector exactly once. If the source is
// identical to the cache, the latter is an exact snapshot for any repair.
static __declspec(thread) int tp_hk_image_mode=-1;
static __declspec(thread) unsigned tp_hk_image_seen,tp_hk_image_hits;
__attribute__((target("avx2")))
static int tp_hk_image_equal(uint8_t *dst,const uint8_t *src,const uint8_t *cache){
    if(tp_hk_image_mode<0){
        const char *s=getenv("TP_SETUP_IMAGE");
        tp_hk_image_mode=s && !strcmp(s,"1")?1:s && !strcmp(s,"2")?2:0;
    }
    if(!tp_hk_image_mode)return tp_stage_equal(dst,src,cache);
    enum { n=81408 };
    // The worker commonly sets the byte at 81348. Restore the whole
    // final block before checking all the remaining bytes in the slot.
    memcpy(dst+n-128,cache+n-128,128);
    __m256i source[4]={0},slot[4]={0};
    for(unsigned i=0;i<n;i+=128){
        for(unsigned j=0;j<4;j++){
            unsigned k=i+32*j;
            __m256i a=_mm256_loadu_si256((const __m256i_u*)(src+k));
            __m256i b=_mm256_loadu_si256((const __m256i_u*)(cache+k));
            __m256i c=_mm256_loadu_si256((const __m256i_u*)(dst+k));
            source[j]=_mm256_or_si256(source[j],_mm256_xor_si256(a,b));
            slot[j]=_mm256_or_si256(slot[j],_mm256_xor_si256(c,b));
        }
    }
    __m256i q=_mm256_or_si256(_mm256_or_si256(source[0],source[1]),_mm256_or_si256(source[2],source[3]));
    if(!_mm256_testz_si256(q,q))return 0; // caller must discard unpublished slot
    q=_mm256_or_si256(_mm256_or_si256(slot[0],slot[1]),_mm256_or_si256(slot[2],slot[3]));
    int clean=_mm256_testz_si256(q,q);
    if(!clean)memcpy(dst,cache,n);
    if(tp_hk_image_mode==2){
        if(memcmp(dst,cache,n)){
            fprintf(stderr,"[grid] mismatch in worker image reuse\n");
            tp_hk_image_mode=0;
            return 0;
        }
        tp_hk_image_hits+=clean;
        ++tp_hk_image_seen;
        if(!(tp_hk_image_seen & (tp_hk_image_seen-1)))
            fprintf(stderr,"[tp-setup-image] tid=%lu prepared=%u hit=%u\n",
                    GetCurrentThreadId(),tp_hk_image_seen,tp_hk_image_hits);
    }
    return 1;
}
