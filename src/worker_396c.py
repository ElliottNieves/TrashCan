"""Guarded specialization of the digest-checked 0x396C SPU packing loop."""
import re


MASKS = {
    20: '01000908 11101918 01000908 11101918',
    47: '03030303 03030303 03030303 03030303',
    49: '1c05040d 0c15141d 1c05040d 0c15141d',
    51: '13121110 23222120 1b1a1918 1f1e1d1c',
    52: '13121110 17161514 1b1a1918 23222120',
    53: '23222120 27262524 2b2a2928 2f2e2d2c',
    54: '13121110 23222120 27262524 2b2a2928',
}


SPLICE = """
static inline __attribute__((always_inline)) u128 tp_396c_splice(u128 a,u128 b) {
    __m128i x=_mm_loadu_si128((const __m128i_u*)&a);
    __m128i y=_mm_loadu_si128((const __m128i_u*)&b);
    u128 r;
    _mm_storeu_si128((__m128i_u*)&r,_mm_alignr_epi8(x,y,8));
    return r;
}

"""


SSE_SHIFT = """
static inline int tp_396c_standard_shift(u128 a){
    __m128i shifts=_mm_loadu_si128((const __m128i_u*)&a);
    return _mm_testz_si128(_mm_xor_si128(shifts,_mm_setr_epi32(59,62,0,0)),
                           _mm_set1_epi32(63));
}
static inline __attribute__((always_inline)) u128 tp_396c_shift(u128 a){
    __m128i x=_mm_loadu_si128((const __m128i_u*)&a);
    __m128i y=_mm_blend_epi16(x,_mm_srli_epi32(x,5),0x03);
    u128 result;
    _mm_storeu_si128((__m128i_u*)&result,_mm_blend_epi16(y,_mm_srli_epi32(x,2),0x0c));
    return result;
}
"""


PAIRS = """/* Each pair uses the same SPU truncation scope and operand order as
 * tp_fma. Canonicalize signed zero, delegating extended lanes and sampled
 * arithmetic checks to tp_round. These four FMA results, the CFLTS 142
 * conversions and the shifted words all have live register exits. */
static inline __attribute__((always_inline)) void tp_396c_math(
    u128 a,u128 b,u128 c,u128 d,u128 shifts,u128 *lo,u128 *hi,u128 *flo,u128 *fhi,u128 *slo,u128 *shi){
    __m256 A=_mm256_set_m128(tp_ps(a),tp_ps(a));
    __m256 B=_mm256_set_m128(tp_ps(d),tp_ps(b));
    __m256 r=_mm256_set_m128(tp_ps(c),tp_ps(c));
    __asm__ volatile("vfmadd231ps %2,%1,%0":"+x"(r):"x"(A),"x"(B));
    __m256i bits=_mm256_castps_si256(r);
    __m256i mag=_mm256_and_si256(bits,_mm256_set1_epi32(0x7fffffff));
    const unsigned mask=_mm256_movemask_ps(_mm256_castsi256_ps(
            _mm256_cmpgt_epi32(mag,_mm256_set1_epi32(0x7f7ffffe))));
#ifdef TP_SERIAL_NUMERIC
    if(__builtin_expect(mask!=0 || tp_interval!=0,0)){
#else
    if(__builtin_expect(mask!=0,0)){
#endif
        *lo=tp_round(_mm256_castps256_ps128(r),a,b,c,3);
        *hi=tp_round(_mm256_extractf128_ps(r,1),a,d,c,3);
        bits=_mm256_castps_si256(_mm256_set_m128(tp_ps(*hi),tp_ps(*lo)));
    }else{
        bits=_mm256_andnot_si256(_mm256_cmpeq_epi32(mag,_mm256_setzero_si256()),bits);
        _mm_storeu_si128((__m128i_u*)lo,_mm256_castsi256_si128(bits));
        _mm_storeu_si128((__m128i_u*)hi,_mm256_extracti128_si256(bits,1));
    }
    /* tp_scaled_int(x,142) shifts by 31. CVTT returns INT_MIN for
     * positive saturation too, so invert those lanes to get INT_MAX. */
    const __m256 scale=_mm256_castsi256_ps(_mm256_set1_epi32(158<<23));
    const __m256i v=_mm256_cvttps_epi32(_mm256_mul_ps(_mm256_castsi256_ps(bits),scale));
    const __m256i over=_mm256_cmpgt_epi32(bits,_mm256_set1_epi32((127<<23)-1));
    const __m256i out=_mm256_xor_si256(v,over);
    _mm_storeu_si128((__m128i_u*)flo,_mm256_castsi256_si128(out));
    _mm_storeu_si128((__m128i_u*)fhi,_mm256_extracti128_si256(out,1));
    const __m256i sh=_mm256_broadcastsi128_si256(_mm_loadu_si128((__m128i_u*)&shifts));
    const __m256i shift=_mm256_and_si256(_mm256_sub_epi32(_mm256_setzero_si256(),sh),_mm256_set1_epi32(63));
    const __m256i rot=_mm256_srlv_epi32(out,shift);
    _mm_storeu_si128((__m128i_u*)slo,_mm256_castsi256_si128(rot));
    _mm_storeu_si128((__m128i_u*)shi,_mm256_extracti128_si256(rot,1));
}
"""


def once(src,old,new):
    if src.count(old)!=1:
        raise ValueError('Review 396C anchor '+old[:52])
    return src.replace(old,new)


def specialize_396c(orig,writes,*,sse=False):
    selectors=re.findall(r'tp_shuffle\(v\d+, v\d+, v(\d+)\)',orig)
    if len(selectors)!=12 or selectors.count('33')!=4 or set(map(int,selectors))!={20,33,47,49,51,52,54}:
        raise ValueError('Review 396C shuffles')
    guard=[]
    fast=orig
    for r,hexmask in MASKS.items():
        mask=bytes.fromhex(hexmask)
        if str(r) in writes or len(mask)!=16:
            raise ValueError(f'Review 396C selector {r}')
        guard.append(f'    static const uint8_t m{r}[16]={{'+','.join(map(str,mask))+'};')
        guard.append(f'    if(memcmp(&ctx->gpr[{r}],m{r},16)){{baseline_396C(ctx);return;}}')
        fast=once(fast,f'u128 v{r}=ctx->gpr[{r}];',f'u128 v{r}; memcpy(&v{r},m{r},16);')
    # v47 splats the low nibble of v45 + v26. Its only possible values
    # are 0 and 8 because v26 advances by 40. v53 minus this splat
    # selects bytes 32..47 (operand A), or 24..39 (B high half, A low
    # half). v33 itself is overwritten by the later LS load. Keep the
    # splat and rotate results as both v7 and v8 are live on exit.
    if '45' in writes or orig.count('v61 = spu_ai(v26, 40);')!=1:
        raise ValueError('Review 396C alignment')
    guard.append('    if((ctx->gpr[45]._u32[0]+ctx->gpr[26]._u32[0])&7u){baseline_396C(ctx);return;}')
    fast=once(fast,'        v33 = spu_sf(v7, v53);\n','')
    for dest,a,b in [(31,17,19),(30,19,22),(29,22,8),(11,17,17)]:
        fast=once(fast,f'v{dest} = tp_shuffle(v{a}, v{b}, v33);',
                  f'v{dest} = (v72._u32[0]&8u) ? tp_396c_splice(v{a},v{b}) : v{a};')
    fast=once(fast,'v8 = spu_rotqby(v38, v72);',
              'v8 = (v72._u32[0]&8u) ? tp_396c_splice(v38,v38) : v38;')
    if sse:
        if '27' in writes:
            raise ValueError('Review 396C shift register')
        # ROTM shifts right by (-word)&63. Verify all four counts before
        # replacing the per-lane shifts. Keep SSE arithmetic unchanged.
        guard.append('    if(!tp_396c_standard_shift(ctx->gpr[27])){baseline_396C(ctx);return;}')
        for cv,rot in [(69,58),(68,59),(67,60),(38,6)]:
            fast=once(fast,f'v{rot} = spu_rotm(v{cv}, v27);',f'v{rot} = tp_396c_shift(v{cv});')
        fast=once(fast,'    u128 v27=ctx->gpr[27];\n','')
        if re.search(r'\bv27\b',fast):
            raise ValueError('Review remaining 396C shift uses')
    else:
        fast=pair_math(fast)
    fast,count=re.subn(r'(v\d+ = tp_shuffle\()',r'[[clang::always_inline]] \1',fast)
    if count!=8:
        raise ValueError('Review 396C fixed shuffles')
    head='    uint8_t *ls=ctx->ls;'
    return [once(orig,'void fast_396C(','void baseline_396C('),SPLICE+(SSE_SHIFT if sse else PAIRS),
            once(fast,head,'\n'.join(guard+[head]))]


def pair_math(fast):
    # Save the second pair's conversion until v8 has consumed old v38.
    # The two pairs retain the original FMA sampling order.
    fast=once(fast,'unsigned prev=tp_begin_rz();','u128 t38; unsigned prev=tp_begin_rz();')
    groups={
        30:'tp_396c_math(v36,v30,v35,v33,v27,&v74,&v73,&v69,&v68,&v58,&v59);',
        29:'tp_396c_math(v36,v29,v35,v31,v27,&v71,&v70,&v67,&t38,&v60,&v6);',
    }
    for arg,fp,cv,rot in [(30,74,69,58),(33,73,68,59),(29,71,67,60),(31,70,38,6)]:
        fast=once(fast,f'v{fp} = tp_fma(v36, v{arg}, v35);',groups.get(arg,''))
        fast=once(fast,f'v{cv} = tp_scaled_int(v{fp}, 142);','v38=t38;' if cv==38 else '')
        fast=once(fast,f'v{rot} = spu_rotm(v{cv}, v27);','')
    return fast
