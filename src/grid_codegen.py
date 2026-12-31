"""Prepare host copies of known grid jobs without modifying lifted sources."""
from pathlib import Path
import argparse, hashlib, json, re
import water_codegen

here = Path(__file__).parent.resolve()
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("root", type=Path, help="generated_spu source directory")
parser.add_argument("out", nargs="?", type=Path, help="defaults to tp_grid beside generated_spu")
parser.add_argument("--water-only", action="store_true", help="emit only the water/oil job into an explicit output directory")
parser.add_argument("--sse", action="store_true", help="use SSE4.1 in grid and serial jobs")
parser.add_argument("--track-only",action="store_true",help="track private workspace writes with original arithmetic")
parser.add_argument("--eastern",action="store_true",help="use the verified Japan/Asia worker layouts")
options = parser.parse_args()
if options.water_only and options.out is None:
    parser.error("--water-only requires a separate output directory")
root = options.root
out = options.out or root.parent / "tp_grid"
out.mkdir(parents=True, exist_ok=True)
images = (root / "spu_workloads.c").read_text()
allowed = {int(n,16) for n in re.findall(r"case (0x\w+):", (here / "parallel.inc").read_text())}
# The same set permits direct LS calls, emits their headers and labels
# generated comparison fixtures. Keep the allowlist exact.
grid_headers={"stencil":"stencil","pressure":"pressure","smooth":"fields",
              "divergence":"fields","expand":"expand","advect":"advect"}
checked_ls=("tp_checked_store","tp_load","tp_row_prefix",*(f"tp_grid_{k}" for k in grid_headers))
ops = {"fa","fs","fm","fma","fms","fnms"}
# Only permit pure register operations within the scoped rounding change.
pure = ops | set("ai il ilhu iohl fsmbi cwd cdd cbd chd shufb and andbi andc or ori xor selb fcgt fceq ceqi rotqbyi rotqby rotmi shli a sf".split())
line_re = re.compile(r"^ +ctx->gpr\[\d+\] = spu_(\w+)\(([a-zA-Z0-9_, >\[\]-]*)\);$")
op_re = re.compile(r"spu_(fa|fs|fm|fma|fms|fnms)\(")
loop_re = re.compile(r"^loc_([0-9A-F]{8}):\n([^{}]*?)^ +if (\(ctx->gpr\[\d+\]\._u32\[0\] == 0\)) goto loc_\1;$",re.M)
reg_re = re.compile(r"ctx->gpr\[(\d+)\]")
# No branches, callbacks or other accesses to the context inside the loop.
local_ops = pure | set("ceq cgti ila andi mpyh mpyui fi frest cflts csflt fesd dfm frds ls_read128 ls_write128".split())
serial_ops = (local_ops - {"dfm","frds","fesd"}) | set("shlqbyi shlqby andi shl sfi cuflt cfltu rotqmbyi rotmai rotm clgti clgt orbi".split())
serial_re = re.compile(r"^ +(?:ctx->gpr\[\d+\] = )?spu_(\w+)\(([a-zA-Z0-9_, >.\[\]+-]*)\);$")

advection = {
    '8f410191d7a21343607a6339f390a37366550ec86483e7c333316b4227cec741': (0, 12, 0x65b780),
    'caffdb2e594864d3b4a3438500c8d6d769bdf2adbc5774f06cb8fbcac2adfec6': (1, 12, 0x684e80),
    'd35084342a7fdf27680cd21d0a1cd81f96abde4132f75a2b604a82b446255bcf': (2, 15, 0x663080),
}
row_digest="3856e257adf955ac7a1a10001e2ed0726c00d1f936a2b0742b84d20e929a5aac"
stencil_digest="e829b4d1969b001dbf4a13871cefc60dd44aa92beb9519c943d1e4260a4d4643"
pressure_digest="4b5e85376ef80c95a423d6ba031c635a2692cf47cc8ed342270971bf02c2829b"
expand_digest="7fc5234ab2f53e86b466615e1e1b3ab5d358b885296aa27f995dc13ab04176d2"
field_loops={
    "b2a64786069d14e8fdbf9e204af279266d69ee11d784ea2a5f42b61e62b0d583": ("divergence",0x67de00,16,17,18,1),
    "45932ed7784a991e91144f4a8d1b6fd275c2c2fe1f7fd14aa35852adeeecd051": ("smooth",0x65dd00,9,11,10,12),
}
if options.eastern:
    # Same input registers and operations, different local temporaries.
    # The row constant also moved to LS 0xc30. Preserve each original
    # loop for the tail so every scratch register gets its own live-out.
    row_digest="afb80ffc04550d02f050120a13cf3a5b496a65d613aa056f9424956eb69b2b08"
    stencil_digest="9d2f1131e73f0b0eb61734ec5c75d987d87cb5e17317a8ba351f2f4b7865ded5"
    pressure_digest="4a555775cd90291b3350727a87d5c0427a02f4a1012e5fd89c57b26a12553c4d"
    expand_digest="c6176581ca86a6b255b002c03866b00f74521e70e420282679c3b71cd1ddf1ee"
    field_loops={
        "d79c8becceea35fef2e79f7b00c6e91931d94625f9fe5e8fe7891cded9cacfe2": ("divergence",0x67de00,16,17,18,1),
        "88b2ca0ec09bdc2f02c3e2dee7942d7cc74fb2677d5ac80332a9f5ada13a3615": ("smooth",0x65dd00,9,11,10,12),
    }
    advection={
        "73dceea7ae804b43523d48ca1a585592a6b82b1de36bce00672292b728bf0740": (0,12,0x65b780),
        "6f75c87fd3de715990e3524e103307b30beccde2727e2ae7bfb9a7fe2578c9de": (1,12,0x684e80),
        "dd7da0670302e3ba24e6ba7bbde6109411d5f88f94c8b01ac765868c1eb375f9": (2,15,0x663080),
    }


def local_loop(m):
    addr,body,test=m.groups()
    if int(addr,16)<0x800 or len(body)<600:
        return m[0]
    reads,writes=set(),set()
    instructions=[]
    for line in body.splitlines():
        line=line.strip()
        if line in ("/* nop */;", "/* branch hint (ignored) */;",""):
            continue
        inst=re.fullmatch(r"(?:ctx->gpr\[(\d+)\] = )?spu_(\w+)\(([^;]+)\);",line)
        if not inst or inst[2] not in local_ops:
            return m[0]
        lhs,op,args=inst.groups()
        if (lhs is None)!=(op=="ls_write128"):
            return m[0]
        rest=reg_re.sub("v",args)
        if op.startswith("ls_"):
            if not rest.startswith("ctx, "):
                return m[0]
            rest=rest[5:]
        if not re.fullmatch(r"(?:v(?:\._u32\[0\])?|0x[\dA-Fa-f]+|[0-9 ,+\-])+",rest):
            return m[0]
        reads.update(set(reg_re.findall(args))-writes)
        if lhs: writes.add(lhs)
        instructions.append((op,line))
    reads.update(set(reg_re.findall(test))-writes)
    local=lambda s:reg_re.sub(r"tp_r\1",s)
    lines=["        if ((tp_private_job || tp_edge_simd) && !g_spu_ls_rdiag && !g_spu_ls_wdiag) {"]
    for r in sorted(reads|writes,key=int):
        init=f" = ctx->gpr[{r}]" if r in reads else ""
        lines.append(f"            u128 tp_r{r}{init};")
    digest=hashlib.sha256(m[0].encode()).hexdigest()
    if digest==row_digest:
        if job_addr!=0x662200 or reads!={"1","21","22","23","24"}:
            raise ValueError("Unexpected loop-carried state in 0x662200")
        lines.extend(["            if(tp_row_prefix(ctx->ls,tp_r21._u32[0],tp_r22._u32[0],tp_r23._u32[0],tp_r1._u32[0],tp_r24._u32[0])) {",
                      "                tp_r21=spu_a(tp_r21,spu_il(4032));",
                      "                tp_r22=spu_a(tp_r22,spu_il(4032));",
                      "                tp_r23=spu_a(tp_r23,spu_il(4032));",
                      "                tp_r24=spu_ai(tp_r24,-252);",
                      "            }"])
    fixture=None
    if digest==stencil_digest:
        fixture="stencil"
        if job_addr!=0x679a80 or reads!={str(r) for r in range(18,26)}:
            raise ValueError('Review grid stencil state')
        lines.extend(["            if(tp_grid_stencil(ctx->ls,tp_r18._u32[0],tp_r19._u32[0],tp_r20._u32[0],tp_r21,tp_r22,tp_r23,tp_r24,tp_r25)) {",
                      "                tp_r18=spu_a(tp_r18,spu_il(4064));",
                      "                tp_r19=spu_ai(tp_r19,-254);",
                      "                tp_r20=spu_a(tp_r20,spu_il(4064));",
                      "            }"])
    if digest==pressure_digest:
        fixture="pressure"
        if job_addr!=0x683180 or reads!={str(i) for i in range(15,24)}:
            raise ValueError("Review the second grid stencil")
        lines.extend(["            if(tp_grid_pressure(ctx->ls,tp_r15._u32[0],tp_r16._u32[0],tp_r17._u32[0],tp_r18._u32[0],tp_r19,tp_r20,tp_r21,tp_r22,tp_r23)) {",
                      "                tp_r15=spu_a(tp_r15,spu_il(4064));",
                      "                tp_r16=spu_a(tp_r16,spu_il(4064));",
                      "                tp_r17=spu_ai(tp_r17,-254);",
                      "                tp_r18=spu_a(tp_r18,spu_il(4064));",
                      "            }"])
    if digest==expand_digest:
        fixture="expand"
        if job_addr!=0x663f00 or reads!={"21","22","23","24"}:
            raise ValueError("Review grid unpack inputs")
        table=0xc10 if options.eastern else 0xc00
        lines.extend([f"            if(tp_grid_expand(ctx->ls,tp_r21._u32[0],tp_r22._u32[0],tp_r23._u32[0],tp_r24._u32[0],{table:#x})) {{",
                      "                tp_r21=spu_a(tp_r21,spu_il(4032));",
                      "                tp_r22=spu_ai(tp_r22,-63);",
                      "                tp_r23=spu_a(tp_r23,spu_il(2016));",
                      "                tp_r24=spu_a(tp_r24,spu_il(2016));",
                      "            }"])
    field=field_loops.get(digest)
    if field:
        which,image,src,dst,count,extra=field
        fixture=which
        if job_addr!=image or reads!={str(r) for r in (src,dst,count,extra)}:
            raise ValueError(f"Review {which} grid inputs")
        arg=f"tp_r{extra}" + ("._u32[0]" if which=="divergence" else "")
        lines.extend([f"            if(tp_grid_{which}(ctx->ls,tp_r{src}._u32[0],tp_r{dst}._u32[0],tp_r{count}._u32[0],{arg})) {{",
                      f"                tp_r{src}=spu_a(tp_r{src},spu_il(4032));",
                      f"                tp_r{dst}=spu_a(tp_r{dst},spu_il(4032));",
                      f"                tp_r{count}=spu_ai(tp_r{count},-252);",
                      "            }"])
    variant=advection.get(digest)
    if variant:
        fixture="advect"
        which, first, image = variant
        if job_addr!=image or reads!={str(i) for i in range(first,first+6)}:
            raise ValueError('Review grid data dependencies')
        args=','.join(f'tp_r{i}._u32[0]' if i<first+4 else f'tp_r{i}' for i in range(first,first+6))
        lines.append(f'            if(tp_grid_advect(ctx->ls,{args},{which})) {{')
        for i in (first,first+2,first+3):
            lines.append(f'                tp_r{i}=spu_a(tp_r{i},spu_il(4080));')
        lines.append(f'                tp_r{first+1}=spu_ai(tp_r{first+1},-255);')
        lines.append('            }')
    # Keep the original environment for double arithmetic. The AVX2
    # cflts/csflt helpers use integer ops and exact int32-to-double widening.
    wide=any(op in ('dfm','frds','fesd') for op,_ in instructions)
    rz=False
    if not wide:
        lines.append("            unsigned tp_prev=tp_begin_rz();")
    lines.append("            do {")
    for op,line in instructions:
        if wide and op in ops and not rz:
            lines.append("                { unsigned tp_prev=tp_begin_rz();")
            rz=True
        if wide and op not in pure and rz:
            lines.append("                  _mm_setcsr(tp_prev); }")
            rz=False
        line=local(op_re.sub(r"tp_\1(",line))
        line=line.replace("spu_ls_read128(ctx,", "tp_load(ctx->ls,").replace("spu_ls_write128(ctx,", "tp_store(ctx->ls,")
        lines.append("                "+line)
    if rz: lines.append("                  _mm_setcsr(tp_prev); }")
    lines.append("            } while "+local(test)+";")
    if not wide: lines.append("            _mm_setcsr(tp_prev);")
    for r in sorted(writes,key=int):
        lines.append(f"            ctx->gpr[{r}] = tp_r{r};")
    lines.extend(["        } else {",m[0],"        }"])
    if fixture:
        candidate='\n'.join(lines)
        baseline=re.sub(r'            if\(tp_grid_'+fixture+r'\([\s\S]*?\n            \}', '', candidate, count=1)
        if baseline==candidate:
            raise ValueError('Missing grid fixture')
        if not variant:
            which=fixture
            dest=out/f'test_{which}.inc'
            candidate=candidate.replace(f'tp_grid_{which}(ctx->ls',f'test_{which}(ctx->ls')
            candidate=candidate.replace('tp_store(ctx->ls,','test_stencil_store(ctx->ls,')
            baseline=baseline.replace('tp_store(ctx->ls,','test_stencil_store(ctx->ls,')
        else:
            dest=out/f'test_advect_{which}.inc'
            candidate=candidate.replace('tp_grid_advect(ctx->ls','test_advect(ctx->ls')
        test='\n'.join(f'static void {name}_{which}(spu_context *ctx){{\n{body}\n}}'
                        for name,body in [('control',m[0]),('prior',baseline),('fast',candidate)])
        dest.write_text(test.replace("spu_ls_read128(","test_load(").replace("spu_ls_write128(","test_store("))
    if "tp_row_prefix(" in "\n".join(lines):
        # Keep the game-derived fixture under the ignored build tree.
        # Use bytewise LS accesses for the control. Both test functions
        # finish the actual 256-iteration loop and expose all live-outs.
        test_src=("static void tp_control(spu_context *ctx){\n"+m[0]+"\n}\n"
                  "static void tp_candidate(spu_context *ctx){\n"+"\n".join(lines)+"\n}\n")
        test_src=test_src.replace("tp_r21=spu_a(tp_r21,spu_il(4032));",
                                  "++prefix_count; tp_r21=spu_a(tp_r21,spu_il(4032));")
        test_src=test_src.replace("spu_ls_read128(","test_load(").replace("spu_ls_write128(","test_store(")
        (out/"test_row.inc").write_text(test_src)
    return "\n".join(lines)

def grid_division(code,folder):
    prefix=folder+"_spu_func_0000"
    body=code[code.index("void "+prefix+"1B50("):code.index("void "+prefix+"1C60(")]
    # The division blocks use the same registers in both layouts. Only
    # the generated image names differ, so pin each complete block.
    expected=("0f0feb97725a150b8276bba12364ebee61755fff8ef18769816789fcc8c99059" if options.eastern else
              "f0b4db4cb0531db9e8c16f1be6de011fe7859b1b51dc03db3b00b877f5420c56")
    if hashlib.sha256(body.encode()).hexdigest()!=expected:
        raise ValueError("Review changed division loop in 0x67ec00")
    branch="{ SPU_DIRECT(ctx, 0x1B78, "+prefix+"1B78); }"
    jump="if (tp_grid_div_prefix(ctx)) { SPU_DIRECT(ctx, 0x1B64, "+prefix+"1B64); }"
    candidate=body.replace(branch,jump+"\n        "+branch,1)
    if candidate==body:
        raise ValueError("Missing 0x1B50 branch")
    # Test the actual generated instruction stream, with local jumps in
    # place of SPU dispatch. Include the original rounding and LS store.
    def fixture(name,src):
        src=re.sub(r"void "+prefix+r"(\w+)\(spu_context\* ctx\) \{",r"label_\1:",src)
        src=src.replace("\n}\n","\n").replace("spu_ls_read128(","test_load(").replace("spu_ls_write128(","test_store(")
        src=re.sub(r"SPU_DIRECT\(ctx, 0x(\w+), \w+\);",r"goto label_\1;",src)
        return "static void "+name+"(spu_context *ctx){\n"+src+"label_1A80: return;\n}\n"
    (out/"test_div.inc").write_text(fixture("div_ref",body)+fixture("div_fast",candidate))
    return code.replace(body,candidate)

def grid_cell(source,code,folder):
    """Keep both branches and every GPR at the first boundary test in 67ec00."""
    entry="void "+folder+"_spu_func_000008A8(spu_context* ctx) {\n"
    branch="        if (ctx->gpr[12]._u32[0] != 0)"
    def head(text):
        start=text.index(entry)+len(entry)
        return text[start:text.index(branch,start)]
    body,prior=head(source),head(code)
    expected=("80da160fd1d6574ef8faa9425eb765fc10f7af68e9ae080cb050fd1a5b46f5e7" if options.eastern else
              "4dd6e887cd062779c3920aa6f9aeea84a66e8cd2715439c2c8eb0294dc3282f8")
    if hashlib.sha256(body.encode()).hexdigest()!=expected:
        raise ValueError("Review changed 0x67ec00 input block")
    # r73 and r68 (r74 and r69 in Japan/Asia) read the same quadword.
    # r47 is a 4-byte rotation of r53 and r48 is a splat. Addition,
    # conversion and subtraction commute with this rotation, lane by lane.
    # r30's 0x00010203 shuffle selector broadcasts the preferred word.
    duplicate,original=(69,74) if options.eastern else (68,73)
    replacements={
        duplicate:f"ctx->gpr[{original}]",
        37:"spu_rotqbyi(ctx->gpr[39], 4)",
        44:"tp_grid_cell_int(ctx->gpr[39])",
        43:"spu_rotqbyi(ctx->gpr[44], 4)",
        40:"tp_grid_cell_float(ctx->gpr[44])",
        38:"spu_rotqbyi(ctx->gpr[40], 4)",
        29:"spu_rotqbyi(ctx->gpr[34], 4)",
        22:"spu_splat_u32(ctx->gpr[34]._u32[0])",
        18:"spu_splat_u32(ctx->gpr[29]._u32[0])",
    }
    fast=op_re.sub(r"tp_\1(",body).replace("spu_ls_read128(ctx,", "tp_load(ctx->ls,")
    for r,rhs in replacements.items():
        fast,count=re.subn(rf"ctx->gpr\[{r}\] = [^;]+;",f"ctx->gpr[{r}] = {rhs};",fast)
        if count!=1:
            raise ValueError("Unexpected 0x8A8 instruction multiplicity")
    candidate=("        if(tp_grid_cell_enabled(ctx)){\n"
               "            unsigned tp_old=tp_begin_rz();\n"+fast+
               "            _mm_setcsr(tp_old);\n        } else {\n"+prior+"        }\n")
    # The prior implementation also uses vectorized LS reads. Exclude
    # diagnostic callbacks from both timed fixtures. The independent
    # reference uses bytewise reads and the original arithmetic.
    def fixture(name,text):
        read="test_load(ctx," if name=="cell_ref" else "tp_load(ctx->ls,"
        return ("static __declspec(noinline) void "+name+"(spu_context *ctx){\n"+
                text.replace("spu_ls_read128(ctx,",read)+"}\n")
    (out/"test_cell.inc").write_text(fixture("cell_ref",body)+fixture("cell_prior",prior)+fixture("cell_fast",candidate))
    if code.count(prior)!=1:
        raise ValueError("Missing unique 0x8A8 grid cell block")
    return code.replace(prior,candidate)

def convert(code,serial=False):
    if serial:
        import worker_codegen
        code,methods=worker_codegen.prepare(code,sse=options.sse,eastern=options.eastern)
    result, block = [], []
    def flush():
        hits = [i for i,s in enumerate(block) if op_re.search(s)]
        if len(hits)>=2:
            a,b=hits[0],hits[-1]+1
            result.extend(block[:a])
            guard="tp_serial_enabled() && !g_spu_ls_rdiag && !g_spu_ls_wdiag" if serial else "tp_private_job || tp_edge_simd"
            result.append('        if('+guard+') { unsigned tp_old=tp_begin_rz();')
            result.extend(op_re.sub(r"tp_\1(",s) for s in block[a:b])
            result.append('            _mm_setcsr(tp_old); } else {')
            result.extend(block[a:b])
            result.append('        }')
            result.extend(block[b:])
        else:
            result.extend(block)
        block.clear()
    for line in (code if serial else loop_re.sub(local_loop,code)).splitlines():
        m=(serial_re if serial else line_re).match(line)
        if (m and m[1] in (serial_ops if serial else pure)) or (serial and line.strip() in ('/* nop */;','/* branch hint (ignored) */;')):
            block.append(line)
        else:
            flush()
            result.append(line)
    flush()
    # Keep worker_codegen's reference loops independent. Do this after
    # grouping arithmetic so that a shuffle never splits a numeric block.
    if serial:
        result=[s.replace("spu_shufb(", "tp_shuffle(") for s in result]
    include='#include "spu_helpers.h"\n'
    if serial: include+='#define TP_SERIAL_NUMERIC 1\n'
    return ("\n".join(result)+"\n").replace('#include "spu_helpers.h"',include+'#include "grid_math.h"\n'+(methods if serial else ""))

def track_grid(code,folder):
    """Cover every LS write in the twelve private jobs, including SIMD stores."""
    entry=f"void {folder}_spu_func_00000000(spu_context* ctx) {{"
    if code.count(entry)!=1 or re.search(r"spu_ls_write(?!128\()|mem(?:cpy|set|move)\(",code):
        raise ValueError("Review grid job entry and LS writers in "+folder)
    code=code.replace(entry,entry+"\n        if(tp_grid_state==TP_UNSEEN)tp_grid_state=TP_TRACKED;")
    code=code.replace("spu_ls_write128(ctx,", "tp_checked_write(ctx,")
    code=code.replace("tp_store(ctx->ls,", "tp_checked_store(ctx->ls,")
    code=code.replace("spu_wrch(ctx, MFC_Cmd,", "tp_checked_cmd(ctx,")
    if "spu_ls_write" in code or "tp_store(" in code or "MFC_Cmd" in code:
        raise ValueError("Untracked grid write in "+folder)
    for line in code.splitlines():
        if "ctx->ls" in line and not any(op+"(ctx->ls," in line for op in checked_ls):
            raise ValueError("Untracked grid access in "+folder)
    return code.replace('#include "grid_math.h"', '#include "grid_math.h"\n#include "grid_writes.h"')

def emit(folder,code):
    dest=out/(folder+".c")
    if not dest.exists() or dest.read_text()!=code:
        dest.write_text(code)
    print(folder)


seen=set()
water_seen=False
serial_seen=False
for name,pos in json.loads((here / "jobs.json").read_text()).items():
    addr=int(pos,16)+0x10000
    serial=addr==0x664d80 and name=="spujob_A4084A2A2EE2BFB4_81408.bin"
    water=addr==0x65ea80 and name=="spujob_1EDE774FD4CA06EC_14160.bin"
    if options.eastern:
        serial=name=="spujob_6DFBD85FE76CEB3F_81408.bin"
        water=name=="spujob_2D7C031E09BFE913_14288.bin"
    if not water and (options.water_only or (addr not in allowed and not serial)):
        continue
    fp=name.split('_')[1]
    folder=re.search(r"register_img\(0x"+fp+r"ULL, (spu_[0-9a-f]+)_spu_func",images)[1]
    job_addr=addr
    source=(root/folder/"spu_recomp.c").read_text()
    if options.track_only:
        # Diagnostic fallback with unmodified arithmetic and store tracking.
        if addr not in allowed:
            continue
        header='#include "spu_helpers.h"'
        if source.count(header)!=1 or "tp_" in source:
            raise ValueError("Check private grid includes for "+folder)
        tracked=track_grid(source.replace(header,header+'\n#include "grid_math.h"'),folder)
        emit(folder,tracked)
        seen.add(addr)
        continue
    if water:
        if water_seen or folder!=(water_codegen.EAST_IMAGE if options.eastern else water_codegen.IMAGE):
            raise ValueError("Review the water/oil registration")
        # This image already runs in serial and private contexts. Keep its
        # original store handling, including full resets for untracked jobs.
        emit(folder,water_codegen.prepare(source,eastern=options.eastern))
        water_seen=True
        continue
    direct_cells=addr==0x67ec00
    if direct_cells:
        source=grid_division(source,folder)
    code=convert(source,serial)
    if direct_cells:
        code=grid_cell(source,code,folder)
    if addr==0x662200 and "tp_row_prefix(" not in code:
        raise ValueError("Review the changed loop at 0x662200 before enabling the row kernel")
    if "tp_row_prefix(" in code:
        constant='#define TP_ROW_CONSTANT 0xc30\n' if options.eastern else ''
        code=code.replace('#include "grid_math.h"', '#include "grid_math.h"\n'+constant+'#include "grid_row.h"')
    if not serial:
        code=track_grid(code,folder)
        if direct_cells:
            code=code.replace('#include "grid_writes.h"', '#include "grid_writes.h"\n#include "grid_div.h"\n#include "grid_cell.h"')
            import grid_interior
            code=grid_interior.prepare(source,code,folder,out,eastern=options.eastern)
        if addr==0x679a80 and code.count("tp_grid_stencil(")!=1:
            raise ValueError("Review the 0x679a80 grid stencil before enabling")
        if addr in {image for _,_,image in advection.values()}:
            if code.count("tp_grid_advect(")!=1:
                raise ValueError(f"Unexpected grid loop in {addr:x}")
        for prefix,header in grid_headers.items():
            if f"tp_grid_{prefix}(" in code:
                code=code.replace('#include "grid_writes.h"', f'#include "grid_writes.h"\n#include "grid_{header}.h"')
        seen.add(addr)
    if 'tp_begin_rz();' not in code:
        continue
    emit(folder,code)
    serial_seen |= serial
if not options.track_only and not water_seen:
    raise ValueError("Water/oil job missing from the manifest")
if options.eastern and not options.water_only and not options.track_only and not serial_seen:
    raise ValueError("Missing eastern serial worker")
if not options.water_only and allowed!=seen:
    raise ValueError("Grid binary list and job manifest disagree")
