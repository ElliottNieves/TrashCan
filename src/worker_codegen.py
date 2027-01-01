"""Localize reviewed, local-store-only sections of the serial SPU worker."""
import hashlib
import re

# Check the entire body including the back-edge test or outgoing branch.
loops = {
    "6694": "73cfd13d1330327b92cadd319d4acd786ffddb2240298b19f64be9781397f8f4",
    "8558": "467904b258d9e0651b4387b3e7cff1622bf5c91d7b38eefe7757f8231ed678ca",
    "8254": "648f99e71c4c4f911f377e621c1b624615aeb6576ba7e166dfd8b1e58726b194",
    "6A8C": "b0a18fdb6acbbc5a99e217a4763a0c4978b65309904211ce1f4de63690ffbfcd",
    "396C": "7824de210acc43b98949f5151a66e1b66e3373a8895413b1e9c225afb43e8044",
}
reg = re.compile(r"ctx->gpr\[(\d+)\]")
rename = {"shufb": "tp_shuffle", "rotqmbi": "tp_shift_bits",
          **{op: "tp_"+op for op in "fa fs fm fma fnms".split()}}

# Fixed word selections in the checked 6A8C body. None are written by
# the loop. Verify each 128-bit input before exposing constants to clang.
def select_words(*lanes):
    return bytes(128 if lane is None else lane*4+byte
                 for lane in lanes for byte in (3,2,1,0))


# All 25 SHUFB selectors in 6694 are invariant. Validate the complete
# controls before folding any constant, including the mixed byte masks.
MASKS_6694 = {
    33: bytes.fromhex('03020100 07060504 80808013 0f0e0d0c'),
    35: bytes.fromhex('03020b0a 13120706 1b1a1716 80808080'),
    36: select_words(0,1,6,7),
    38: select_words(6,7,0,1),
    50: select_words(2,6,2,6),
    57: bytes.fromhex('13120100 17160504 1b1a0908 1f1e0d0c'),
    75: select_words(1,2,3,3),
    76: select_words(0,4,2,6),
    77: select_words(0,4,1,5),
    79: select_words(1,5,0,4),
    80: select_words(1,5,3,7),
    82: select_words(3,7,1,5),
    83: select_words(2,6,0,4),
}


def specialize_6694(orig, writes, sse=False):
    selectors = re.findall(r'tp_shuffle\(v\d+, v\d+, v(\d+)\)', orig)
    if len(selectors)!=25 or set(map(int,selectors))!=set(MASKS_6694):
        raise ValueError('Review 6694 shuffles')
    headers = []
    if sse:
        if orig.count('spu_frest(')!=1 or orig.count('spu_fi(')!=1:
            raise ValueError('Review 6694 reciprocal sites')
        headers.append('#include "spu_reciprocal.h"')
        orig = orig.replace('spu_frest(', 'tp_recip_estimate(')
        orig = orig.replace('spu_fi(', 'tp_fraction_interpolate(')
    guard = []
    fast = orig
    for r, mask in MASKS_6694.items():
        var = f'u128 v{r}=ctx->gpr[{r}];'
        if str(r) in writes or orig.count(var)!=1 or len(mask)!=16:
            raise ValueError(f'Review 6694 selector {r}')
        guard.append(f'    static const uint8_t m{r}[16]={{'+','.join(map(str,mask))+'};')
        guard.append(f'    if(memcmp(&ctx->gpr[{r}],m{r},16)){{baseline_6694(ctx);return;}}')
        fast = fast.replace(var, f'u128 v{r}; memcpy(&v{r},m{r},16);')
    if fast.count('spu_gbh(')!=4:
        raise ValueError('Review 6694 bit gathers')
    fast = fast.replace('spu_gbh(', 'tp_gather_halfword_bits(')
    # Keep constant selectors visible inside the shuffle. Preserve the
    # existing inlining of the twenty arithmetic calls after cloning.
    fast, n = re.subn(r'(v\d+ = tp_(?:shuffle|fma|fm|fnms)\()',
                      r'[[clang::always_inline]] \1', fast)
    if n!=45:
        raise ValueError('Review 6694 arithmetic sites')
    entry = '    uint8_t *ls=ctx->ls;'
    if fast.count(entry)!=1:
        raise ValueError('Missing 6694 guard point')
    return [*headers, orig.replace('void fast_6694(', 'void baseline_6694('),
            fast.replace(entry, '\n'.join(guard+[entry]))]


MASKS_6A8C = {
    33: select_words(0,0,0,0),
    51: select_words(None,None,3,7),
    52: select_words(None,None,2,6),
    56: select_words(3,7,None,None),
    57: select_words(2,6,None,None),
    60: select_words(0,1,4,5),
    61: select_words(1,0,5,4),
    63: select_words(0,2,4,6),
    77: bytes([255])*16,
}


def specialize_6a8c(orig, writes):
    guard = []
    fast = orig
    for r, mask in MASKS_6A8C.items():
        var = f'u128 v{r}=ctx->gpr[{r}];'
        if str(r) in writes or orig.count(var)!=1:
            raise ValueError(f'Review 6A8C selector {r}')
        guard.append(f'    static const uint8_t m{r}[16]={{'+','.join(map(str,mask))+'};')
        guard.append(f'    if(memcmp(&ctx->gpr[{r}],m{r},16)){{baseline_6A8C(ctx);return;}}')
        fast = fast.replace(var, '' if r==77 else f'u128 v{r}; memcpy(&v{r},m{r},16);')
    # Both v16 (comparison masks AND arithmetic sign bits) and v78
    # (CLGTI) are 0 or all ones per lane. For y=0xffffffff, z-x*y
    # returns z if x=0. Otherwise the negative result saturates to
    # 0xffffffff for either z, by the SPU extended-exponent rules.
    expr = 'tp_fnms(v16, v77, v78)'
    if orig.count(expr)!=1 or orig.count('spu_shlqbii(')!=2:
        raise ValueError('Review 6A8C operation counts')
    fast = fast.replace(expr,'spu_or(v16, v78)')
    fast, n = re.subn(r'spu_shlqbii\((v\d+), 4\)',r'tp_shl4(\1)',fast)
    if n!=2 or re.search(r'\bv77\b',fast):
        raise ValueError('Review 6A8C operands')
    # A second copy of the loop changes the compiler's inlining decisions.
    # Keep FM and FS local in this hot body. Preserve exact rare-lane calls.
    fast, n = re.subn(r'(v\d+ = tp_f[sm]\()', r'[[clang::always_inline]] \1', fast)
    if n!=12:
        raise ValueError('Review 6A8C arithmetic sites')
    entry = '    uint8_t *ls=ctx->ls;'
    if fast.count(entry)!=1:
        raise ValueError('Missing 6A8C guard point')
    return [orig.replace('void fast_6A8C(', 'void baseline_6A8C('),
            fast.replace(entry, '\n'.join(guard+[entry]))]


# Preserve the first five capture IDs. Each new pair covers only the
# straight-line prefix, stopping before any trampoline or branch. Hash
# the whole function, including its register moves after the first exit.
transforms = {
    "121D4": ("c0ff21e8663e1aeddc7fe0646161d0fbea7adfd840bfc79eb75de82edc99928d", "ctx->pc = "),
    "1259C": ("4375a9c32a8fee8725891b2230dc8e37d836a2f535bfff0f6b841177de8c57de", "if ("),
}


EAST_DIGEST="bca8928873656d89d7671feb3425bcbff42d0e246059b9f0e19157f9b1c0fc61"
# The eastern worker uses the same register sequences 16 bytes later.
# Two loop exits and one transform's outgoing branch target moved too.
EAST_BODIES={
    "6A8C":"aab14f9898885497690b1bd4b28f70107005669332a7ecc1e9f336bd0d499cb2",
    "396C":"5bd6fe20a521a726b3651c34326466642ac4c0283879397c88082192f512dd02",
    "1259C":"bef9428d4c3216380bc55cf8f88e4bf28575b476535d328756462550fbd61d74",
}


def sections(code,eastern=False):
    if eastern and hashlib.sha256(code.encode()).hexdigest()!=EAST_DIGEST:
        raise ValueError("Review the changed eastern serial worker")
    def location(pc):
        return f"{int(pc,16)+16:X}" if eastern else pc
    for index, (pc, digest) in enumerate(loops.items()):
        if eastern:
            digest=EAST_BODIES.get(pc,digest)
        label = "loc_0000"+location(pc)
        begin, end = label+":\n", "goto "+label+";"
        body = code.split(begin)[1].split(end)[0]
        if hashlib.sha256(body.encode()).hexdigest() != digest or code.count(end) != 1:
            raise ValueError("Review SPU loop "+pc)
        head, branch = body.split("        if (")
        condition, tail = branch.split(") ", 1)
        outgoing = ""
        if tail:
            # Exit on the original condition, before the two carry moves.
            outgoing, carry = tail.split("\n", 1)
            assert outgoing.startswith("{ SPU_DIRECT(")
            head += "        if ("+condition+") break;\n"+carry
            condition = "1"
        source = "    do {\n"+head+"    } while ("+condition+");"
        # Keep the original label, branch condition and back-edge in the
        # control. The caller handles the one external exit after either path.
        control = begin+body+end
        if outgoing:
            control = control.replace(outgoing, "return;")
        yield index, pc, control, source, begin+body+end, outgoing
    for index, (pc, (digest, boundary)) in enumerate(transforms.items(), len(loops)):
        if eastern:
            digest=EAST_BODIES.get(pc,digest)
        marker = "_spu_func_000"+location(pc)+"(spu_context* ctx) {\n"
        if code.count(marker)!=1:
            raise ValueError("Missing worker transform "+pc)
        body = code.split(marker)[1].split("\n}")[0]
        if hashlib.sha256(body.encode()).hexdigest()!=digest:
            raise ValueError("Review worker transform "+pc)
        prefix = body[:body.index("\n        "+boundary)]
        if not prefix or code.count(prefix)!=1:
            raise ValueError("Ambiguous worker transform "+pc)
        yield index, pc, prefix, prefix, prefix, ""


def prepare(code,sse=False,eastern=False):
    methods = ['#include "worker_loop.h"']
    for index, pc, control, source, original, outgoing in sections(code,eastern):
        if "SPU_" in source or "spu_wrch" in source or "spu_rdch" in source:
            raise ValueError("Cannot replay a loop with external effects")
        regs = sorted(set(reg.findall(source)), key=int)
        writes = sorted(set(re.findall(reg.pattern+r" = ", source)), key=int)
        fast = reg.sub(r"v\1", source)
        fast = fast.replace("spu_ls_read128(ctx,", "tp_load(ls,").replace("spu_ls_write128(ctx,", "tp_store(ls,")
        if "ctx" in fast:
            raise ValueError("Unexpected context access in loop "+pc)
        for old, new in rename.items():
            fast = fast.replace("spu_"+old+"(", new+"(")
        if pc in transforms:
            # Keep integer conversions under SPU truncation. Avoid spilling
            # 128-bit local registers at every hot vector helper call.
            fast = re.sub(r"spu_cuflt\((v\d+), 155\)", r"tp_unsigned155(\1)", fast)
            fast = re.sub(r"(v\d+ = tp_(?:shuffle|fm|fma)\()", r"[[clang::always_inline]] \1", fast)
        if pc in ("6694","396C"):
            fast = re.sub(r"spu_cflts\((v\d+), (142|170)\)", r"tp_scaled_int(\1, \2)", fast)
        if pc=="8254":
            fast = re.sub(r"spu_csflt\((v\d+), 155\)", r"tp_signed155(\1)", fast)
            fast = re.sub(r"spu_cuflt\((v\d+), 123\)", r"tp_unsigned123(\1)", fast)
        # The original double-width TwoSum path expects round-to-nearest.
        # Preserve its results under any other host setting.
        guard = (["    if((_mm_getcsr() & 0xffc0u)!=0x1f80u){",
                  "        unsigned csr=_mm_getcsr();control_"+pc+"(ctx);_mm_setcsr(csr);return;",
                  "    }"] if pc in transforms or (sse and pc=="8558") else [])
        methods.extend([
            "static __declspec(noinline) void control_"+pc+"(spu_context *ctx) {", control, "}",
            "static __declspec(noinline) void fast_"+pc+"(spu_context *ctx) {",
            *guard, "    uint8_t *ls=ctx->ls;",
            *[f"    u128 v{r}=ctx->gpr[{r}];" for r in regs],
            "    unsigned prev=tp_begin_rz();", fast, "    _mm_setcsr(prev);",
            *[f"    ctx->gpr[{r}]=v{r};" for r in writes], "}",
        ])
        if pc=="121D4":
            from hk_vertex_head import specialize
            pos=next(i for i,s in enumerate(methods) if s.startswith("static __declspec(noinline) void fast_121D4("))
            methods[pos:]=specialize("\n".join(methods[pos:]))
        if pc=="6694":
            pos=next(i for i,s in enumerate(methods) if s.startswith("static __declspec(noinline) void fast_6694("))
            methods[pos:]=specialize_6694("\n".join(methods[pos:]),writes,sse=sse)
        if pc=="8558":
            from worker_8558 import specialize_8558
            pos=next(i for i,s in enumerate(methods) if s.startswith("static __declspec(noinline) void fast_8558("))
            methods[pos:]=specialize_8558("\n".join(methods[pos:]),writes,sse=sse)
        if pc=="396C" and not sse:
            from worker_396c import specialize_396c
            pos=next(i for i,s in enumerate(methods) if s.startswith("static __declspec(noinline) void fast_396C("))
            methods[pos:]=specialize_396c("\n".join(methods[pos:]),writes)
        if pc=="8254":
            # Four shuffles share a loop-invariant selector. The observed
            # identity case forwards operand A. Keep the full shuffle for
            # arbitrary masks. Only SSE lacks per-lane variable word shifts.
            if "17" in writes:
                raise ValueError("Control is no longer invariant")
            pos=next(i for i,s in enumerate(methods) if s.startswith("static __declspec(noinline) void fast_8254("))
            from worker_8254 import fixed_adds, vector_shifts
            orig=fixed_adds("\n".join(methods[pos:]))
            if sse:
                orig=vector_shifts(orig)
            candidate,n=re.subn(r"tp_shuffle\((v\d+), v\d+, v17\)",r"\1",orig)
            candidate=candidate.replace("    u128 v17=ctx->gpr[17];\n","")
            if n!=4 or re.search(r'\bv17\b',candidate):
                raise ValueError("Review identity shuffle count")
            guard="""    static const uint8_t identity[16]={3,2,1,0,7,6,5,4,11,10,9,8,15,14,13,12};
    if(memcmp(&ctx->gpr[17],identity,16)){baseline_8254(ctx);return;}
    uint8_t *ls=ctx->ls;"""
            methods[pos:]=[orig.replace("void fast_8254(","void baseline_8254("),
                           candidate.replace("    uint8_t *ls=ctx->ls;",guard)]
        if pc=="6A8C":
            pos=next(i for i,s in enumerate(methods) if s.startswith("static __declspec(noinline) void fast_6A8C("))
            from worker_6a8c import fuse_6a8c
            methods[pos:]=specialize_6a8c("\n".join(methods[pos:]),writes)
            methods[-1]=fuse_6a8c(methods[-1])
        actual=int(pc,16)+(16 if eastern else 0)
        call = f"tp_worker_loop(ctx,{index},0x{actual:X},control_{pc},fast_{pc});"
        if pc in transforms:
            call = "if(tp_use_transform()) { "+call+" } else {\n"+original+"\n        }"
        code = code.replace(original, "        "+call+("\n        "+outgoing if outgoing else ""))
    return code, "\n".join(methods)
