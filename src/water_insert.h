#pragma once
// Include after spu_helpers.h on both x86 worker paths.
// CWD and CDD select one or two whole words from the first operand.
// Keep the mask in the guest register, including when it is reused.
static inline u128 tp_cwd(u128 a, int offset) {
    static const uint32_t words[4][4]={
        {0x00010203,0x14151617,0x18191a1b,0x1c1d1e1f},
        {0x10111213,0x00010203,0x18191a1b,0x1c1d1e1f},
        {0x10111213,0x14151617,0x00010203,0x1c1d1e1f},
        {0x10111213,0x14151617,0x18191a1b,0x00010203}
    };
    u128 r;
    memcpy(&r, words[((a._u32[0]+(uint32_t)offset)>>2)&3], sizeof(r));
    return r;
}
static inline u128 tp_cdd(u128 a, int offset) {
    static const uint32_t pairs[2][4]={
        {0x00010203,0x04050607,0x18191a1b,0x1c1d1e1f},
        {0x10111213,0x14151617,0x00010203,0x04050607}
    };
    u128 r;
    memcpy(&r, pairs[((a._u32[0]+(uint32_t)offset)>>3)&1], sizeof(r));
    return r;
}
// For these two controls bit 4 selects the unmodified destination
// byte. All other bytes come from repeated word zero or pair zero.
static inline u128 tp_insert_word(u128 a, u128 b, u128 control) {
    __m128i words=_mm_shuffle_epi32(spu__xl(a),0);
    return spu__xs(_mm_blendv_epi8(words,spu__xl(b),_mm_slli_epi16(spu__xl(control),3)));
}
static inline u128 tp_insert_pair(u128 a, u128 b, u128 control) {
    __m128i pairs=_mm_unpacklo_epi64(spu__xl(a),spu__xl(a));
    return spu__xs(_mm_blendv_epi8(pairs,spu__xl(b),_mm_slli_epi16(spu__xl(control),3)));
}
