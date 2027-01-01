"""Exact specialization of the digest-checked 0x8558 loop in the 0x664d80 job."""
import hashlib
import re


MASKS = {
    20: '00050000 04030000 05040000 00000000',
    102: '07060504 0b0a0908 17161514 1b1a1918',
}

# SSE4.1 lacks per-lane variable shifts. Let clang fold the four ROTM
# operations when their invariant counts select shifts of 4, 6, 4 and 0.
SSE_MASKS = {**MASKS, 61: 'fcffffff faffffff fcffffff 00000000'}


FOUR_LANE = r"""
/* Only for FI following FRSQEST, whose result has no sign and exponent
 * >= 62. The implicit leading one contributes 2^32 to the magnitude.
 * A borrow therefore needs one normalization shift and cannot underflow. */
static inline __attribute__((always_inline)) u128 tp_8558_fi(u128 a,u128 estimate) {
    const __m128i x=_mm_loadu_si128((const __m128i_u*)&a);
    const __m128i e=_mm_loadu_si128((const __m128i_u*)&estimate);
    const __m128i base19=_mm_slli_epi32(_mm_srli_epi32(e,10),19);
    const __m128i step=_mm_and_si128(e,_mm_set1_epi32(0x3ff));
    const __m128i y=_mm_and_si128(x,_mm_set1_epi32(0x7ffff));
    const __m128i product=_mm_mullo_epi32(step,y);
    const __m128i big=_mm_cmpeq_epi32(_mm_max_epu32(base19,product),base19);
    const __m128i delta=_mm_sub_epi32(base19,product);
    const __m128i frac=_mm_blendv_epi8(_mm_srli_epi32(delta,8),_mm_srli_epi32(delta,9),big);
    const __m128i mant=_mm_set1_epi32(0x7fffff);
    const __m128i adj=_mm_andnot_si128(big,_mm_set1_epi32(0x800000));
    const __m128i exp=_mm_sub_epi32(_mm_andnot_si128(mant,e),adj);
    u128 out;
    _mm_storeu_si128((__m128i_u*)&out,_mm_or_si128(exp,_mm_and_si128(frac,mant)));
    return out;
}
"""


PAIRED = r"""
/* Two FRSQEST and FI pairs, all integer lanes. v77 also needs the second
 * estimate on loop exit. Use the same upstream estimate table as the SPU
 * reference. FRSQEST produces exponents 62..189 or 255 and no sign bit.
 * FI's possible decrement therefore never underflows, even at exponent 255
 * input. The only outputs are the original estimate and truncated FI words. */
static inline __attribute__((always_inline)) void tp_8558_pairs(
        u128 a,u128 b,u128 *first,u128 *second,u128 *estimate_b) {
    const __m256i x=_mm256_set_m128i(_mm_loadu_si128((const __m128i_u*)&b),
                                     _mm_loadu_si128((const __m128i_u*)&a));
    const __m256i exp=_mm256_and_si256(_mm256_srli_epi32(x,23),_mm256_set1_epi32(255));
    const __m256i idx=_mm256_and_si256(_mm256_srli_epi32(x,18),_mm256_set1_epi32(63));
    const __m256i mant=_mm256_set1_epi32(0x7fffff);
    const __m256i lut=_mm256_i32gather_epi32((const int*)spu_frsqest_fraction_lut,idx,4);
    const __m256i frac=_mm256_and_si256(lut,mant);
    const __m256i one=_mm256_set1_epi32(1);
    const __m256i normal=_mm256_sub_epi32(_mm256_set1_epi32(190),
                          _mm256_srli_epi32(_mm256_add_epi32(exp,one),1));
    const __m256i rexp=_mm256_blendv_epi8(normal,_mm256_set1_epi32(255),
                           _mm256_cmpeq_epi32(exp,_mm256_setzero_si256()));
    const __m256i estimate=_mm256_or_si256(_mm256_slli_epi32(rexp,23),frac);
    _mm_storeu_si128((__m128i_u*)estimate_b,_mm256_extracti128_si256(estimate,1));

    /* The full (implicit one + base) << 19 term is 2^32 + base19.
     * If base19 < product the exact value needs one normalization shift.
     * Truncating after that shift uses only the low 32 bits either way. */
    const __m256i base19=_mm256_slli_epi32(_mm256_srli_epi32(frac,10),19);
    const __m256i step=_mm256_and_si256(frac,_mm256_set1_epi32(0x3ff));
    const __m256i y=_mm256_and_si256(x,_mm256_set1_epi32(0x7ffff));
    const __m256i product=_mm256_mullo_epi32(step,y);
    const __m256i big=_mm256_cmpeq_epi32(_mm256_max_epu32(base19,product),base19);
    const __m256i delta=_mm256_sub_epi32(base19,product);
    const __m256i interpolated=_mm256_blendv_epi8(_mm256_srli_epi32(delta,8),
                                                  _mm256_srli_epi32(delta,9),big);
    const __m256i adjusted=_mm256_sub_epi32(rexp,_mm256_andnot_si256(big,one));
    const __m256i out=_mm256_or_si256(_mm256_slli_epi32(adjusted,23),
                                      _mm256_and_si256(interpolated,mant));
    _mm_storeu_si128((__m128i_u*)first,_mm256_castsi256_si128(out));
    _mm_storeu_si128((__m128i_u*)second,_mm256_extracti128_si256(out,1));
}
"""


def once(src,old,new):
    if src.count(old)!=1:
        raise ValueError('Review 8558 anchor '+old[:52])
    return src.replace(old,new)


def inline_8558(source):
    result,count=re.subn(r'(v\d+ = tp_(?:shuffle|fm|fa|fs|fma)\()',r'[[clang::always_inline]] \1',source)
    if count!=20:
        raise ValueError('Review 8558 arithmetic and shuffles')
    return result


def variable_shifts(source):
    from worker_8254 import SHIFT, columns

    # The final two inputs are shuffled after the first shift. Compute all
    # four shifts together after both shuffles and before overwriting v31.
    lines=source.split('\n')
    indices=[i for i,line in enumerate(lines) if ' = spu_rotm(' in line]
    if len(indices)!=4:
        raise ValueError('Review 8558 variable shift count')
    start,end=indices[0],indices[-1]+1
    block='\n'.join(lines[start:end])
    if hashlib.sha256(block.encode()).hexdigest()!='eea17ec13b7aefab681d054feb4da3770170965eac1b3c75d14e6760b51bf1ea':
        raise ValueError('Review 8558 variable shift inputs')
    rows=SHIFT.findall(block)
    if len(rows)!=4:
        raise ValueError('Review 8558 shift patterns')
    lines[indices[1]]=columns(rows)
    for i in (indices[3],indices[2],indices[0]):
        del lines[i]
    return '\n'.join(lines)


def specialize_8558(orig,writes,sse=False):
    # The worker_codegen.py digest pins the entire original loop. Six fixed
    # shuffles use v20 or v102. Preserve the other four variable selectors.
    selectors=re.findall(r'tp_shuffle\(v\d+, v\d+, v(\d+)\)', orig)
    if len(selectors)!=10 or selectors.count('20')!=4 or selectors.count('102')!=2:
        raise ValueError('Review 8558 fixed shuffles')
    if sse:
        # FI follows the same two FRSQEST operations for every selector.
        # Both paths keep the original MXCSR and local-store handling.
        orig=once(orig,'spu_fi(v11, v77)','tp_8558_fi(v11, v77)')
        orig=once(orig,'spu_fi(v10, v4)','tp_8558_fi(v10, v4)')
    fast=orig
    guard=[]
    for r,hexmask in (SSE_MASKS if sse else MASKS).items():
        mask=bytes.fromhex(hexmask)
        if str(r) in writes or len(mask)!=16:
            raise ValueError(f'Review 8558 selector {r}')
        guard.append(f'    static const uint8_t m{r}[16]={{'+','.join(map(str,mask))+'};')
        guard.append(f'    if(memcmp(&ctx->gpr[{r}],m{r},16)){{baseline_8558(ctx);return;}}')
        fast=once(fast,f'u128 v{r}=ctx->gpr[{r}];',f'u128 v{r}; memcpy(&v{r},m{r},16);')
    if not sse:
        # v10 and v11 remain intact until both FI operations. v4's estimate is
        # dead after FI, while v77 must equal the second estimate at loop exit.
        fast=once(fast,'        v4 = spu_frsqest(v10);\n','')
        fast=once(fast,'        v77 = spu_frsqest(v11);\n','')
        fast=once(fast,'        v5 = spu_fi(v11, v77);','        tp_8558_pairs(v10,v11,&v4,&v5,&v77);')
        fast=once(fast,'        v4 = spu_fi(v10, v4);\n','')
    fast=inline_8558(fast)
    head='    uint8_t *ls=ctx->ls;'
    fast=once(fast,head,'\n'.join(guard+[head]))
    baseline=once(orig,'void fast_8558(','void baseline_8558(')
    if sse:
        return [FOUR_LANE,inline_8558(variable_shifts(baseline)),fast]
    return [baseline,PAIRED,fast]
