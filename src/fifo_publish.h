#pragma once
#include <stdint.h>
#include <string.h>

// A jump to its own IO address is the title's wait instruction. A host
// memcpy may overwrite it before copying the remainder of the DMA. Keep
// the original word until all other bytes of this same PUT are in place.
// The source is the issuing worker's private LS. This never synthesizes a
// command or changes the order of separate transfers.
static inline uint32_t tp_copy_fifo_packet(uint8_t *dst,const uint8_t *src,
                                            uint32_t size,uint32_t io){
    if(size>=8 && size<=16384 && !(io&3u) && !((uintptr_t)dst&3u) &&
       io<=0x20000000u-size){
        for(uint32_t i=0;i<=size-4;i+=4){
            uint32_t *word=(uint32_t*)(dst+i);
            uint32_t old=__builtin_bswap32(__atomic_load_n(word,__ATOMIC_RELAXED));
            if(old!=((io+i)|1u) && old!=((io+i)|0x20000000u))continue;
            uint32_t replacement;
            memcpy(&replacement,src+i,4);
            if(i)memcpy(dst,src,i);
            if(i+4<size)memcpy(dst+i+4,src+i+4,size-i-4);
            __atomic_store_n(word,replacement,__ATOMIC_RELEASE);
            return i;
        }
    }
    memcpy(dst,src,size);
    return UINT32_MAX;
}
