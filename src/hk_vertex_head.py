"""Specialize the validated transform prefix of the 664d80 graphics worker.

Fold fixed selectors only after testing all of them. Collapse the arithmetic
range checks up to the first visible write, leaving the aliased tail in place.
"""
from pathlib import Path
import re

MASKS={
  63:"0b0a090803020100070605040f0e0d0c",
  68:"070605040b0a0908030201000f0e0d0c",
  97:"088080800a8080800c8080800e808080",
  98:"0f0e0d0c"*4,
  99:"0b0a0908"*4,
  100:"07060504"*4,
  102:"03020100"*4,
  103:"1f1e1d1c070605040b0a090880808080",
  104:"808080800f0e0d0c1f1e1d1c80808080",
  105:"13801180178015801b8019801f801d80",
  106:"00808080028080800480808006808080",
}

def specialize(orig):
    if orig.count("void fast_121D4(")!=1 or orig.count("tp_store(")!=4:
        raise ValueError("Review transform boundaries")
    table=["static const u128 tp_vh_masks[]={"]
    checks=["    __m128i masks=_mm_setzero_si128();"]
    trial=orig
    for i,(r,s) in enumerate(MASKS.items()):
        table.append("    {._u8={"+",".join(map(str,bytes.fromhex(s)))+"}},")
        checks.append(f"""    masks=_mm_or_si128(masks,_mm_xor_si128(
        _mm_loadu_si128((const __m128i_u*)(ctx->gpr+{r})),
        _mm_loadu_si128((const __m128i_u*)(tp_vh_masks+{i}))));""")
        old=f"u128 v{r}=ctx->gpr[{r}];"
        if trial.count(old)!=1 or f"v{r} = " in trial:
            raise ValueError("Review a selector written by the guest")
        trial=trial.replace(old,f"u128 v{r}=tp_vh_masks[{i}];")
    table.append("};")
    checks.append("""    static __declspec(thread) int enabled=-1;
    if(enabled<0)enabled=getenv("TP_LEGACY_VERTEX_HEAD")==NULL;
    if(!enabled || !_mm_testz_si128(masks,masks)){
        baseline_121D4(ctx);return;
    }
    __m128i w0=_mm_or_si128(_mm_loadu_si128((const __m128i_u*)(ctx->gpr+44)),_mm_loadu_si128((const __m128i_u*)(ctx->gpr+45)));
    __m128i w1=_mm_or_si128(_mm_loadu_si128((const __m128i_u*)(ctx->gpr+46)),_mm_loadu_si128((const __m128i_u*)(ctx->gpr+71)));
    __m128i high=_mm_srli_si128(_mm_or_si128(w0,w1),8);
    if(!_mm_testz_si128(high,high)){
        if(_mm_extract_epi32(high,1))tp_vh_four(ctx);
        else tp_vh_three(ctx);
        return;
    }""")
    entry,body=trial.split("    uint8_t *ls=ctx->ls;")
    if "control_121D4(ctx)" not in entry or "tp_begin_rz()" in entry:
        raise ValueError("Review transform rounding guard")
    split=body.index("        tp_store(")
    before,after=body[:split],body[split:]
    if re.search(r"ctx->gpr\[\d+\]\s*=|tp_store\(",entry+before):
        raise ValueError("Unexpected commit before the first store")

    # Only fast_121D4 dispatches the private helpers, after the MXCSR and
    # selector checks. The pinned prefix splats lane 3 via v98 into v14..17
    # and lane 2 via v99 into v18..21. Skip a set only if all four inputs
    # in that lane are bitwise zero. The preceding multiply-add has already
    # canonicalized each accumulator and SPU zero products preserve it.
    def path(weights):
        if weights==2:
            head=entry+"\n".join(checks)
        else:
            name={3:"tp_vh_three",4:"tp_vh_four"}[weights]
            head=f"static __declspec(noinline) void {name}(spu_context *ctx) {{"
        prefix=before
        if weights<4:
            regs="1[4-7]" if weights==3 else "(?:1[4-9]|20|21)"
            pattern=r"\[\[clang::always_inline\]\] (v\d+ = )tp_fma\(v"+regs+r", v\d+, (v\d+)\);"
            prefix,n=re.subn(pattern,r"\1\2;",prefix)
            if n!=12*(4-weights):
                raise ValueError(f"Review zero-weight sites ({n})")
        i=0
        def bundle(m):
            nonlocal i
            i+=1
            return "tp_havok_"+m[1]+f"(&peaks[{i%4}],"
        prefix=re.sub(r"tp_(fm|fma)\(",bundle,prefix)
        if i!=12*(weights+1) or after.count("tp_fm(")!=8:
            raise ValueError((i,after.count("tp_fm(")))
        return head+"""
    __m128i peaks[4]={0};
    uint8_t *ls=ctx->ls;"""+prefix+"""        __m128i peak=_mm_max_epi32(_mm_max_epi32(peaks[0],peaks[1]),_mm_max_epi32(peaks[2],peaks[3]));
        if(__builtin_expect(tp_havok_special(peak)!=0,0)){
            _mm_setcsr(prev);
            baseline_121D4(ctx);
            return;
        }
"""+after
    return ['#include "havok_math.h"',*table,orig.replace('void fast_121D4(', 'void baseline_121D4('),
            path(4),path(3),path(2)]

if __name__=="__main__":
    base=Path(__file__).resolve().parents[1]
    job="spu_26c8f99452810de80b30c0245d44b3bbdb2de9a3f8e5c75114979dc4064c1810"
    src=(base/"build-probe/tp_grid"/(job+".c")).read_text()
    parts=src[:src.index("void "+job+"_spu_func_00000000(")]
    if "void baseline_121D4(" not in parts:
        start=parts.index("static __declspec(noinline) void fast_121D4(")
        end=parts.index("\n}",start)+2
        parts=parts[:start]+"\n".join(specialize(parts[start:end]))+parts[end:]
    dst=base/".local/hk-head"
    dst.mkdir(exist_ok=True)
    (dst/"loops.inc").write_text(parts)
    fixture=(base/"probe/bench_spu.c").read_text()
    fixture=fixture.replace("        if(i&4){","""        if(i%5!=0){
            if(i%5==1){
                for(unsigned j=0;j<SPU_LS_SIZE;j+=4){
                    uint32_t value=(noise()&0x807fffff)|0x3f000000;
                    memcpy(input.ls_store+j,&value,4);
                }
                for(unsigned r=0;r<128;r++)for(unsigned lane=0;lane<4;lane++)
                    input.gpr[r]._u32[lane]=(noise()&0x807fffff)|0x3f000000;
            }
"""+'\n'.join(f"            input.gpr[{r}]=tp_vh_masks[{i}];" for i,r in enumerate(MASKS))+"""
            for(int r=44;r<=46;r++)input.gpr[r]._u64[1]=0;
            input.gpr[71]._u64[1]=0;
            if(i%5==2) input.gpr[71]._u32[0]=0x7fc00000;
            if(i%5==3) input.gpr[93]=input.gpr[94];
            if(i%5==4) input.gpr[98]._u8[i%16]^=1;
        }
        if(i&4){""")
    # Time a warm batch without reusing modified inputs. The only four
    # stores are at r93 + 0..48. Restore them even when they wrap around.
    fixture=fixture.replace("    uint64_t a=tick();\n    fn(dst);", """    uint64_t a=tick();
    int repeats=(fn==fast_121D4 || fn==baseline_121D4)?32:1;
    if(repeats==1)fn(dst);
    else for(int n=0;n<repeats;n++){
        memcpy(dst->gpr,input.gpr,sizeof(input.gpr));
        for(int j=0;j<4;j++){
            unsigned at=(input.gpr[93]._u32[0]+16u*j)&0x3fff0u;
            memcpy(dst->ls+at,input.ls_store+at,16);
        }
        fn(dst);
    }""").replace("    return b-a;", "    return (b-a)/repeats;")
    (dst/"test.c").write_text(fixture.replace("0x121d4,control_121D4","0x121d4,baseline_121D4"))
