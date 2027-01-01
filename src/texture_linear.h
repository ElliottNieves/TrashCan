#pragma once
#include <tmmintrin.h>

// A copy level starts on a 512-byte boundary and a row starts on a
// 256-byte boundary. A compressed surface supplies block rows. Validate
// all levels before allocating the destination or recording the first copy.
static uint64_t tp_upload_bytes(const tex_level_t *levels,u32 count){
    uint64_t bytes=0;
    for(u32 i=0;i<count;i++){
        const uint64_t pitch=((uint64_t)levels[i].row_bytes+255u)&~255ull;
        if(!pitch || !levels[i].rows || pitch>UINT32_MAX)return 0;
        bytes=(bytes+511u)&~511ull;
        const uint64_t size=pitch*levels[i].rows;
        if(size>UINT32_MAX || bytes+size>UINT32_MAX)return 0;
        bytes+=size;
    }
    return bytes;
}

// Only the two linear 32-bit channel orders which already have a fast
// decoder. Each upload row may have a different alignment from its source.
// The upload heap is write-combined. Never read or modify it in place.
static int tp_direct_linear(u32 width,u32 height,u32 pitch,u32 span,u32 remap){
    return (remap==0xaa1b || remap==0xaae4) &&
           pitch>=width*4 && height && pitch<=span/height;
}
__attribute__((target("ssse3")))
static void tp_linear_upload(u8 *dst,u32 dp,const u8 *src,u32 sp,
                             u32 width,u32 height,u32 remap){
    const __m128i order=remap==0xaa1b?
        _mm_setr_epi8(2,1,0,3,6,5,4,7,10,9,8,11,14,13,12,15):
        _mm_setr_epi8(1,2,3,0,5,6,7,4,9,10,11,8,13,14,15,12);
    for(u32 y=0;y<height;y++){
        const u8 *in=src+(size_t)y*sp;
        u8 *out=dst+(size_t)y*dp;
        u32 x=0;
        for(;x+4<=width;x+=4){
            const __m128i p=_mm_loadu_si128((const __m128i_u*)(in+4*x));
            _mm_storeu_si128((__m128i_u*)(out+4*x),_mm_shuffle_epi8(p,order));
        }
        for(;x<width;x++){
            u32 v;
            memcpy(&v,in+4*x,sizeof v);
            if(remap==0xaa1b)v=(v&0xff00ff00u)|((v&255u)<<16)|((v>>16)&255u);
            else v=(v>>8)|(v<<24);
            memcpy(out+4*x,&v,sizeof v);
        }
    }
}
