"""Generate local collision and integration helpers from reviewed SPU images."""
from hashlib import sha256
from pathlib import Path
import re
import havok_codegen as hk
import hk_collision_axes as loops
import hk_collision_loops
from build_havok import change_unit

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build-probe"
LATCH = re.compile(r"        spu_wrch\(ctx, MFC_(LSA|EAH|EAL|Size|TagID|WrTagMask), (ctx->gpr\[\d+\])\);")
FIELDS = dict(LSA="lsa", EAH="eah", EAL="eal", Size="size", TagID="tag", WrTagMask="tag_mask")
ALLOWED = hk.REGISTER | {"ls_read128"}
OPS = re.compile(r"spu_(fa|fs|fm|fma|fms|fnms)\(")
EAST_COVERAGE = {"collide": (1440,246), "integrate": (1298,252)}

def verify_channels(path=OUT/"tp_channels.c"):
    s=path.read_text(encoding="utf-8")
    from havok_ack import original as reviewed_ack
    reviewed_ack(s)
    a=s.index("void spu_wrch(spu_context* ctx, uint32_t channel, u128 value)")
    b=s.index("    if (channel_is_mfc(channel))",a)
    h=sha256(s[a:b].encode()).hexdigest()
    if h!="f42ccd12f45652263879d71b7c2c021614f74f6a7ceb799966c7e88531741a29":
        raise ValueError(f"Review parameter writes {h}")

def latch(m):
    name,v=m.groups()
    field="ctx->mfc_"+FIELDS[name]
    value=v+"._u32[0]"+(" & 0x1Fu" if name=="TagID" else "")
    return f"""        if(hk_try_args()==1) {field}={value};
        else {{
    {m[0]}
            if(hk_args_mode==2) hk_report(&hk_args_checked,"params",{field}!=({value}),__LINE__);
        }}"""

def grouped(lines):
    """Share a range guard only within pure register spans of a checked region.

    Rounding is already set once for the outer region. Any LS access splits
    the group. No register is committed on the exceptional path, so the
    preceding per-instruction implementation can handle extended values
    without replaying a memory access or an externally visible operation.
    """
    pending = []

    def flush():
        normal = ["    " + OPS.sub(r"hk_\1(", line) for line in pending]
        if sum(bool(OPS.search(line)) for line in pending) < 3:
            return normal
        local, steps, destinations = hk.register_steps(pending)
        commit = [f"                    g[{i}]=v{i};" for i in destinations]
        return [
            "            {",
            "                int committed=0;",
            "                if(__builtin_expect(hk_ops_mode==1,1)){",
            "                    u128 *g=ctx->gpr;",
            *("            "+line for line in local),
            "                    __m128i peak=_mm_setzero_si128();",
            *("            "+line for line in steps),
            "                    if(__builtin_expect(!tp_havok_special(peak),1)){",
            *("    "+line for line in commit),
            "                        committed=1;",
            "                    }",
            "                }",
            "                if(__builtin_expect(!committed,0)){",
            *("        "+line for line in normal),
            "                }",
            "            }",
        ]

    for line in lines:
        op=hk.EXPR.fullmatch(line)
        if (op and op[2] in hk.REGISTER and
                re.fullmatch(r"(?:v|0x[0-9a-fA-F]+|[0-9 ,\-])+", hk.GPR.sub("v", op[3]))):
            pending.append(line)
        elif line.strip() in ("/* nop */;", "/* branch hint (ignored) */;"):
            pending.append(line)
        else:
            yield from flush()
            pending.clear()
            yield "    " + OPS.sub(r"hk_\1(", line)
    yield from flush()


EAST_IMAGES = {
    "collide": ("spu_aa55af02edf070135f3bf8ff5e837863eeaf549350ecd1f1ab8565672ba86fb5",
                "12ce3f9a799ead23d6f1456f7e4b680fcabeda539a271d955cd309eebb90a2de"),
    "integrate": ("spu_85e0f9afa98144475c9cb3eb2797b0658b85beb3eba5c05b139facddc5d0d8ba",
                  "f3a44c743a0f2bf7906fe505c94c67a434e970806c56f7d77e4c7997dc4b3240"),
}


def ticket_wait(source,kind,eastern):
    # GETLLAR followed by a halfword owner comparison. The failure branch
    # retries the whole loop. Parking after repeated failures never changes
    # the comparison or grants a ticket, even on timeout or a spurious wake.
    offsets = ({"collide":"11DFC","integrate":"17ADC"} if eastern else
               {"collide":"119B4","integrate":"173AC"})
    label = "loc_000" + offsets[kind]
    test = f"if (ctx->gpr[{36 if eastern else 30}]._u16[0] == 0)"
    branch = f"{test} goto {label};"
    if source.count(branch)!=1 or source.count(label+":")!=1:
        raise ValueError("Review Havok ticket owner comparison")
    source=source.replace(label+":","    unsigned tp_ticket_spins=0;\n"+label+":")
    return source.replace(branch,
        f"{test} {{ if (++tp_ticket_spins >= 12) hk_ticket_wait(ctx); goto {label}; }}")


def task_sync(source,kind,eastern):
    # Preserve every nonzero event acknowledgement. Only calls from a
    # reviewed image with the expected number of sites reach this helper.
    source,n=re.subn(r"(?m)^        spu_wrch\(ctx, SPU_WrEventAck, (ctx->gpr\[\d+\])\);$",
                     r"        hk_ack(ctx, \1);",source)
    if n!={"collide":6,"integrate":2}[kind]:
        raise ValueError("Review event acknowledgement sites")
    return ticket_wait(source,kind,eastern)


def eastern_wait(kind,source,fixture=None):
    # The axes block has a different layout. Only use the two collision
    # loops with checked operations and register mappings on this image.
    if sha256(source.encode()).hexdigest()!=EAST_IMAGES[kind][1] or source.count(hk.INCLUDE)!=1:
        raise ValueError("Review changed eastern ticket loop image")
    refs = ""
    if kind=="collide":
        source,refs = hk_collision_loops.emit(source,eastern=True)
    return arithmetic(kind,task_sync(source,kind,True),refs,fixture,eastern=True)


def emit(kind, source, blocks=True, fixture=None):
    if sha256(source.encode()).hexdigest()!=hk.IMAGES[kind][1]:
        raise ValueError("Review changed image")
    refs=""
    if kind=="collide":
        source,refs=loops.emit(source)
    if not blocks:
        return source.replace(hk.INCLUDE,hk.INCLUDE+"\n"+refs)
    return arithmetic(kind,task_sync(source,kind,False),refs,fixture,eastern=False)


def arithmetic(kind,source,refs,fixture,*,eastern):
    # On the Japanese and Asian layout a local store access always closes
    # the rounding scope. All reads and writes stay outside each group.
    allowed = hk.REGISTER if eastern else ALLOWED
    out, pending, sites=[], [], []
    latches=ops=runs=0
    def flush():
        nonlocal ops,runs
        if len(sites)<3:
            out.extend(pending)
        else:
            first,last=sites[0],sites[-1]+1
            ops+=len(sites)
            runs+=1
            out.extend(pending[:first])
            test_start=len(out)
            out.append("        if(hk_try_ops()){")
            out.append("            unsigned hk_prev=tp_begin_rz();")
            out.extend(grouped(pending[first:last]))
            out.append("            _mm_setcsr(hk_prev);")
            out.append("        }else{")
            out.extend(pending[first:last])
            out.append("        }")
            if fixture is not None:
                fixture.append("\n".join(out[test_start:]))
            out.extend(pending[last:])
        sites.clear()
        pending.clear()
    for line in source.splitlines():
        m=hk.EXPR.fullmatch(line)
        if (m and m[2] in allowed and not re.search(r"\w+\(",m[3])) or \
            (not eastern and re.fullmatch(r"        spu_ls_write128\(ctx, [^();]+\);",line)) or \
            line.strip() in ("/* nop */;", "/* branch hint (ignored) */;"):
            if m and m[2] in hk.ARITH:
                if not re.fullmatch(r"ctx->gpr\[\d+\](?:, ctx->gpr\[\d+\]){1,2}",m[3]):
                    raise ValueError("Arithmetic must have simple register operands")
                sites.append(len(pending))
            pending.append(line)
            continue
        flush()
        m=LATCH.fullmatch(line)
        if m:
            latches+=1
            line=latch(m)
        out.append(line)
    flush()
    print(kind,ops,"ops in",runs,"regions,",latches,"parameter writes")
    if latches!={"collide":429,"integrate":470}[kind] or ops<500:
        raise ValueError("Unexpected coverage")
    if eastern and (ops,runs) != EAST_COVERAGE[kind]:
        raise ValueError("Review eastern arithmetic boundaries")
    regional = "#define HK_EASTERN_TASK 1\n" if eastern else ""
    include=hk.INCLUDE+f'\n#define HK_UNIT_NAME "{kind}"\n'+regional+'#include "hk_blocks.h"\n'+refs
    return "\n".join(out).replace(hk.INCLUDE,include)+"\n"

def write(path, data):
    if not path.exists() or path.read_text(encoding="utf-8")!=data:
        path.write_text(data,encoding="utf-8")

def production(out,eastern=False):
    """Keep both original images and the experiment-only task harness out of the patch."""
    verify_channels(out/"tp_channels.c")
    dest=out/"tp_havok"
    dest.mkdir(exist_ok=True)
    images = EAST_IMAGES if eastern else hk.IMAGES
    for name,(image,_) in images.items():
        source=out/"generated_spu"/image/"spu_recomp.c"
        transform = eastern_wait if eastern else emit
        write(dest/(image+".c"),transform(name,source.read_text()))

def prepare():
    import havok_local_mfc as mfc
    import hk_sync_variant as sync
    verify_channels()
    paths=mfc.prepare()
    rule=paths["local_mfc.ninja"]
    sync_rule=sync.rules()
    if "hk_sync_channels.c.obj" not in sync_rule:
        raise ValueError("Review changed sync test")
    rule=rule.replace("tp_channels.c.obj","hk_trial_channels.c.obj")
    rule=rule.replace(r"\tp_channels.c ||",r"\tp_havok\trial_channels.c ||")
    rule=rule.replace("tp_local_mfc_runtime.lib","tp_hk_trial_runtime.lib")
    folder=OUT/"tp_havok"
    folder.mkdir(exist_ok=True)
    write(folder/"trial_channels.c",sync.sources()["channels.c"])
    write(folder/"local_mfc_workload.c",paths["tp_havok/local_mfc_workload.c"])
    for name,(image,_) in hk.IMAGES.items():
        s=(OUT/"generated_spu"/image/"spu_recomp.c").read_text()
        write(folder/("trial_"+name+".c"),emit(name,s))
        rule=change_unit(rule,image,"trial_"+name)
    write(OUT/"hk_trial.ninja",rule)

if __name__=="__main__":
    import sys
    if len(sys.argv)==1:
        prepare()
    elif len(sys.argv)==3 and sys.argv[1] in ("--production","--production-east"):
        production(Path(sys.argv[2]),sys.argv[1]=="--production-east")
    else:
        raise SystemExit("usage: hk_blocks.py [--production BUILD | --production-east BUILD]")
