"""Pin the direct cell paths and emit offline comparison fixtures for 67ec00."""
from pathlib import Path
import hashlib
import re


def prepare(source, code, folder, out):
    prefix = "void " + folder + "_spu_func_0000"
    block = source[source.index(prefix+"0878("):source.index(prefix+"0AC0(")]
    if hashlib.sha256(block.encode()).hexdigest() != "c654a4139621a35cdbe7b4bb55bc5b7b84cf0644170e05950a44dfe6e20a7be6":
        raise ValueError("Review 67ec00 direct grid cell paths")
    gate = "if(tp_grid_cell_enabled(ctx)){"
    if code.count(gate)!=1 or code.count('#include "grid_cell.h"')!=1:
        raise ValueError("Missing 67ec00 guards")
    candidate = code.replace(gate,gate+"\n            tp_grid_interior(ctx);")
    candidate = candidate.replace('#include "grid_cell.h"', '#include "grid_cell.h"\n#include "grid_interior.h"')
    # Stop *before* either mixed boundary path and after the row exit.
    # Compare all registers there, including the caller's live temporaries.
    def fixture(name, text):
        lines = ["static int "+name+"(spu_context *ctx){", "    goto cell_8A8;"]
        for addr in (0x878,0x890,0x8a0,0x8a8,0xa88):
            entry = prefix+f"{addr:04X}(spu_context* ctx) {{"
            start = text.index(entry)+len(entry)
            body = text[start:text.index("\n}",start)]
            if addr == 0x8a8:
                branch="if (ctx->gpr[31]._u32[0] == 0)"
                body=body[:body.index("\n",body.index(branch))]+"\n        return 1;"
            body=re.sub(r"SPU_DIRECT\(ctx, 0x([0-9A-F]+), \w+\);",r"goto cell_\1;",body)
            body=body.replace("spu_ls_read128(ctx,", "test_load(ctx,")
            body=body.replace("tp_checked_write(ctx,", "test_interior_write(ctx,")
            body=body.replace("spu_ls_write128(ctx,", "test_interior_write(ctx,")
            lines.extend([f"cell_{addr:X}:",body])
        return "\n".join(lines+["cell_AC0: return 2;", "cell_A60: return 0;", "}\n"])
    (out/"test_interior.inc").write_text(fixture("inside_ref",source)+
        fixture("inside_prior",code)+fixture("inside_fast",candidate))
    return candidate


if __name__ == "__main__":
    import argparse
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("build",type=Path)
    p.add_argument("out",type=Path)
    args=p.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    job,=(args.build/"tp_grid").glob("spu_2fe61ab504a39979*.c")
    source=(args.build/"generated_spu"/job.stem/"spu_recomp.c").read_text()
    prior=job.read_text().replace('#include "grid_interior.h"\n','').replace("            tp_grid_interior(ctx);\n","")
    prepare(source,prior,job.stem,args.out)
