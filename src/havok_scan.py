"""Pin the closed hkpCollide support-point loop to its reviewed body."""
from hashlib import sha256
from pathlib import Path
import sys
from havok_codegen import IMAGES

SUPPORT_DIGEST = "4f9b69232258a00c24b97ed8fc92fdf66263c24cd2a102e92f55d47099bf66ab"


def scan(source):
    if sha256(source.encode()).hexdigest() != IMAGES["collide"][1]:
        raise ValueError("Unexpected hkpCollide image")
    begin = source.index("loc_0000C1B0:")
    branch = "goto loc_0000C1B0;"
    end = source.index(branch,begin)+len(branch)
    loop = source[begin:end]
    if sha256(loop.encode()).hexdigest() != SUPPORT_DIGEST:
        raise ValueError("Review changed support-point scan")
    return loop


def test_source(source):
    loop = scan(source).replace("ctx->gpr", "g")
    loop = loop.replace("spu_ls_write128(ctx,", "baseline_write(ls,")
    loop = loop.replace("spu_ls_read128(ctx,", "baseline_read(ls,")
    if "ctx" in loop:
        raise ValueError("Unexpected extra state")
    return "static __declspec(noinline) void baseline(u128 *g,uint8_t *ls){\n"+loop+"\n}\n"


def generate(source):
    loop = scan(source)
    anchor = '#include "spu_helpers.h"'
    if source.count(anchor)!=1 or source.count("goto loc_0000C1B0;")!=1:
        raise ValueError("Unexpected jump into the optimized scan")
    reference = ("static inline void tp_scan_reference(spu_context *ctx){\n"+loop+"\n}\n"
                 '#include "havok_scan_check.h"')
    out = source.replace(loop, "        tp_scan_run(ctx);",1)
    return out.replace(anchor,anchor+"\n"+reference)


if __name__ == "__main__":
    root, out = map(Path, sys.argv[1:])
    out.mkdir(parents=True,exist_ok=True)
    source = (root/IMAGES["collide"][0]/"spu_recomp.c").read_text()
    (out/"test_havok_scan.inc").write_text(test_source(source))
    (out/"scan.c").write_text(generate(source))
