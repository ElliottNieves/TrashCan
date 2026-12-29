/* Common compact streams. Read exactly the declared element width. Keep the
 * raw float bits, including zero signs and NaN payloads. The upstream half
 * decoder flushes subnormals to signed zero, unlike hardware F16C. */
#include <smmintrin.h>
static struct {
    int enabled;
    u64 fast, fallback, vertices;
} tp_unpack;

static inline __m128i tp_load_words(const u8 *p,unsigned bytes) {
    __m128i v=_mm_setzero_si128();
    memcpy(&v,p,bytes);
    return v;
}
static inline __m128i tp_be_float(const u8 *p,unsigned bytes) {
    __m128i v=_mm_shuffle_epi8(tp_load_words(p,bytes),
        _mm_setr_epi8(3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12));
    return bytes==16 ? v : _mm_insert_epi32(v,0x3f800000,3);
}
static inline __m128i tp_be_half(const u8 *p,unsigned bytes) {
    const __m128i h=_mm_shuffle_epi8(tp_load_words(p,bytes),
        _mm_setr_epi8(1,0,-1,-1,3,2,-1,-1,5,4,-1,-1,7,6,-1,-1));
    const __m128i sign=_mm_slli_epi32(_mm_and_si128(h,_mm_set1_epi32(0x8000)),16);
    const __m128i mag=_mm_and_si128(h,_mm_set1_epi32(0x7fff));
    const __m128i exp=_mm_srli_epi32(mag,10);
    const __m128i bits=_mm_slli_epi32(mag,13);
    const __m128i normal=_mm_add_epi32(bits,_mm_set1_epi32(112<<23));
    const __m128i special=_mm_or_si128(bits,_mm_set1_epi32(0x7f800000));
    __m128i result=_mm_blendv_epi8(normal,special,_mm_cmpeq_epi32(exp,_mm_set1_epi32(31)));
    result=_mm_or_si128(sign,_mm_andnot_si128(_mm_cmpeq_epi32(exp,_mm_setzero_si128()),result));
    return bytes==8 ? result : _mm_insert_epi32(result,0x3f800000,3);
}
static inline __m128i tp_byte4(const u8 *p,int normalized) {
    __m128 v=_mm_cvtepi32_ps(_mm_cvtepu8_epi32(tp_load_words(p,4)));
    if(normalized)v=_mm_div_ps(v,_mm_set1_ps(255.0f));
    return _mm_castps_si128(v);
}
static inline __m128i tp_short_attr(const u8 *p,unsigned bytes,int normalized) {
    const __m128i v=_mm_shuffle_epi8(tp_load_words(p,bytes),
        _mm_setr_epi8(1,0,3,2,5,4,7,6,-1,-1,-1,-1,-1,-1,-1,-1));
    __m128 result=_mm_cvtepi32_ps(_mm_cvtepi16_epi32(v));
    if(normalized)result=_mm_div_ps(result,_mm_set1_ps(32767.0f));
    __m128i bits=_mm_castps_si128(result);
    return bytes==8 ? bits : _mm_insert_epi32(bits,0x3f800000,3);
}
static inline __m128i tp_cmp_attr(const u8 *p) {
    u32 w=((u32)p[0]<<24)|((u32)p[1]<<16)|((u32)p[2]<<8)|p[3];
    int x=(int)((w&2047u)^1024u)-1024;
    int y=(int)(((w>>11)&2047u)^1024u)-1024;
    int z=(int)((w>>22)^512u)-512;
    __m128 v=_mm_cvtepi32_ps(_mm_setr_epi32(x,y,z,1));
    return _mm_castps_si128(_mm_div_ps(v,_mm_setr_ps(1023.f,1023.f,511.f,1.f)));
}

/* Match rsx_vertex_element_index for plain streams only. A failed guard
 * restarts the whole draw with rsx_vertex_fetch_many before any upload. */
#define TP_UNPACK_LOOP(convert) do {                                             \
    for(u32 i=0;i<count;i++){                                                    \
        u32 element=(refs[i].vertex_id+refs[i].base_index)&0xfffffu;             \
        u32 delta=element-f->stable_first;                                       \
        if(delta>span)return 0;                                                  \
        const u8 *p=f->stable_base+(size_t)delta*f->stride;                       \
        __m128i v=(convert);                                                     \
        memcpy(dst+(size_t)i*stride,&v,16);                                      \
    }                                                                            \
} while(0)

static int tp_unpack_try(const rsx_vertex_fetch_plan *plan,const rsx_vertex_ref *refs,
                         u32 count,u8 *out) {
    const u32 stride=plan->layout.stride;
    for(u32 slot=0;slot<plan->layout.count;slot++){
        const u32 attr=plan->layout.attrs[slot];
        const rsx_vertex_fetch_attr *f=&plan->attr[attr];
        const u32 type=f->desc.type,n=f->desc.size;
        u8 *dst=out+16u*slot;
        if(!type || !n){
            for(u32 i=0;i<count;i++)memcpy(dst+(size_t)i*stride,f->default_value,16);
            continue;
        }
        if(!f->stable_base || f->stable_last<f->stable_first ||
           !rsx_vertex_freq_plain(f->desc.frequency,(plan->divider_mask>>attr)&1u) ||
           n>4 || f->elem_size!=rsx_vertex_attrib_size(type,n))return 0;
        const u32 span=f->stable_last-f->stable_first;
        switch(type*8+n){
        case RSX_VTX_TYPE_FLOAT*8+1: TP_UNPACK_LOOP(tp_be_float(p,4));break;
        case RSX_VTX_TYPE_FLOAT*8+2: TP_UNPACK_LOOP(tp_be_float(p,8));break;
        case RSX_VTX_TYPE_FLOAT*8+3: TP_UNPACK_LOOP(tp_be_float(p,12));break;
        case RSX_VTX_TYPE_FLOAT*8+4: TP_UNPACK_LOOP(tp_be_float(p,16));break;
        case RSX_VTX_TYPE_HALF*8+1: TP_UNPACK_LOOP(tp_be_half(p,2));break;
        case RSX_VTX_TYPE_HALF*8+2: TP_UNPACK_LOOP(tp_be_half(p,4));break;
        case RSX_VTX_TYPE_HALF*8+3: TP_UNPACK_LOOP(tp_be_half(p,6));break;
        case RSX_VTX_TYPE_HALF*8+4: TP_UNPACK_LOOP(tp_be_half(p,8));break;
        case RSX_VTX_TYPE_UNORM8*8+4: TP_UNPACK_LOOP(tp_byte4(p,1));break;
        case RSX_VTX_TYPE_UINT8*8+4: TP_UNPACK_LOOP(tp_byte4(p,0));break;
        case RSX_VTX_TYPE_SNORM16*8+2: TP_UNPACK_LOOP(tp_short_attr(p,4,1));break;
        case RSX_VTX_TYPE_SNORM16*8+3: TP_UNPACK_LOOP(tp_short_attr(p,6,1));break;
        case RSX_VTX_TYPE_SNORM16*8+4: TP_UNPACK_LOOP(tp_short_attr(p,8,1));break;
        case RSX_VTX_TYPE_SINT16*8+2: TP_UNPACK_LOOP(tp_short_attr(p,4,0));break;
        case RSX_VTX_TYPE_SINT16*8+3: TP_UNPACK_LOOP(tp_short_attr(p,6,0));break;
        case RSX_VTX_TYPE_SINT16*8+4: TP_UNPACK_LOOP(tp_short_attr(p,8,0));break;
        case RSX_VTX_TYPE_CMP32*8+1:
        case RSX_VTX_TYPE_CMP32*8+2:
        case RSX_VTX_TYPE_CMP32*8+3:
        case RSX_VTX_TYPE_CMP32*8+4: TP_UNPACK_LOOP(tp_cmp_attr(p));break;
        default: return 0;
        }
    }
    return 1;
}
#undef TP_UNPACK_LOOP

static int tp_unpack_many(const rsx_vertex_fetch_plan *plan,const rsx_vertex_ref *refs,
                          u32 count,u8 *out) {
    if(tp_unpack.enabled && count>=4){
        if(tp_unpack_try(plan,refs,count,out)){
            tp_unpack.fast++;
            tp_unpack.vertices+=count;
            return 1;
        }
        tp_unpack.fallback++;
    }
    return rsx_vertex_fetch_many(plan,refs,count,out);
}
