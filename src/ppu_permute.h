#pragma once
#include <immintrin.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// PPU vector registers are stored in byte order. VPERM selects one byte
// per lane from the concatenation A || B using only the low five bits.
namespace tp_perm {
static const bool reference=std::getenv("TP_PPU_REFERENCE")!=nullptr;
static const bool verify=std::getenv("TP_PPU_CHECK")!=nullptr;
static __declspec(noinline) void original_sldoi(void *dst,const void *a,const void *b,unsigned shift){
    unsigned char tmp[32];
    std::memcpy(tmp,a,16);
    std::memcpy(tmp+16,b,16);
    std::memcpy(dst,tmp+shift,16);
}
static __declspec(noinline) void compare_sldoi(__m128i value,const void *a,const void *b,unsigned shift){
    unsigned char ref[16];
    original_sldoi(ref,a,b,shift);
    if(std::memcmp(&value,ref,16)){
        std::fprintf(stderr,"[tp-ppu-fail] VSLDOI shift=%u\n",shift);
        std::abort();
    }
    static thread_local unsigned long long count;
    ++count;
    if(!(count&(count-1)))std::fprintf(stderr,"[tp-vsldoi] checked=%llu\n",count);
}
// PPU registers are already in guest byte order. PALIGNR takes its low
// bytes from the second operand. Read both inputs before writing an alias.
template<unsigned shift>
__attribute__((target("ssse3"))) static inline void sldoi(void *dst,const void *a,const void *b){
    static_assert(shift<16);
    if(reference){original_sldoi(dst,a,b,shift);return;}
    __m128i out=_mm_loadu_si128((const __m128i_u*)a);
    if constexpr(shift!=0)
        out=_mm_alignr_epi8(_mm_loadu_si128((const __m128i_u*)b),out,shift);
    if(verify)compare_sldoi(out,a,b,shift);
    _mm_storeu_si128((__m128i_u*)dst,out);
}
static __declspec(noinline) void original(void *dst,const void *va,const void *vb,const void *vc) {
    auto a=static_cast<const uint8_t*>(va),b=static_cast<const uint8_t*>(vb),c=static_cast<const uint8_t*>(vc);
    uint8_t tmp[16];
    for(int i=0;i<16;++i){
        const uint8_t sel=c[i]&31;
        tmp[i]=sel<16?a[sel]:b[sel-16];
    }
    std::memcpy(dst,tmp,16);
}
static __declspec(noinline) void compare(__m128i value,const void *a,const void *b,const void *c) {
    unsigned char ref[16];
    original(ref,a,b,c);
    if(std::memcmp(&value,ref,sizeof ref)){
        std::fprintf(stderr,"[tp-ppu-fail] VPERM\n");
        std::abort();
    }
    static thread_local unsigned long long count;
    ++count;
    if(!(count&(count-1)))std::fprintf(stderr,"[tp-permute] checked=%llu\n",count);
}
__attribute__((target("ssse3,sse4.1"))) static inline void run(void *dst,const void *a,const void *b,const void *c) {
    if(reference){original(dst,a,b,c);return;}
    // PSHUFB ignores bits 4..6 but zeros a byte when bit 7 is set.
    __m128i sel=_mm_and_si128(_mm_loadu_si128((const __m128i_u*)c),_mm_set1_epi8(31));
    __m128i left=_mm_shuffle_epi8(_mm_loadu_si128((const __m128i_u*)a),sel);
    __m128i right=_mm_shuffle_epi8(_mm_loadu_si128((const __m128i_u*)b),sel);
    __m128i out=_mm_blendv_epi8(left,right,_mm_slli_epi16(sel,3));
    if(verify)compare(out,a,b,c);
    // Any source, including the selector, may be the destination.
    _mm_storeu_si128((__m128i_u*)dst,out);
}
}
