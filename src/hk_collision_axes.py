"""Optional extension of the collision-loop candidate at 0x1A510.

generate() includes hk_collision_loops plus a single register-only block.
The standalone entry point only writes the fixture in .local/hk-collision.
"""
from hashlib import sha256
from pathlib import Path
import re

from havok_codegen import IMAGES, GPR, INCLUDE
import hk_collision_loops


def extract(source):
    image, digest = IMAGES["collide"]
    if sha256(source.encode()).hexdigest()!=digest:
        raise ValueError("Review changed collision image")
    name=f"{image}_spu_func_0001A510(spu_context* ctx) {{"
    block=source.split(name,1)[1].split("\n}",1)[0]
    first=block.index("        ctx->gpr[77] = spu_fm(")
    end=block.index(";",block.index("        ctx->gpr[26] = spu_fm("))+1
    body=block[first:end]
    if source.count(body)!=1 or sha256(body.encode()).hexdigest()!="2ca6c0b4ee5904a583a3a5fce50571e375bda2143ce3d8a4c5b95546388bf2a2":
        raise ValueError("Review changed geometry block")
    inputs=set()
    outputs=set()
    for line in body.splitlines():
        if line.strip()=="/* nop */;":
            continue
        out,expr=line.split(" = ")
        inputs.update(set(map(int,GPR.findall(expr)))-outputs)
        outputs.add(int(GPR.search(out)[1]))
    if inputs & outputs != {3,10,32,33} or len(outputs)!=49:
        raise ValueError("Review geometry fallback inputs")
    return body


def reference(body):
    ref=body.replace("ctx->gpr","g")
    if "ctx" in ref:
        raise ValueError("Non-register dependency")
    return ("static __declspec(noinline) void tp_hka_ref(u128 *g){\n"+ref+
            '\n}\n#ifdef TP_SSE_GRID\n#define tp_hka_run tp_hka_ref\n#else\n#include "hk_collision_axes.h"\n#endif\n')


def emit(source):
    body=extract(source)
    out,refs=hk_collision_loops.emit(source)
    if refs.count('#include "hk_collision_loops.h"')!=1 or out.count(body)!=1:
        raise ValueError("Collision candidate order changed")
    out=out.replace(body,"        tp_hka_run(ctx->gpr);")
    return out,refs+"\n"+reference(body)


def generate(source):
    body,refs=emit(source)
    return body.replace(INCLUDE,INCLUDE+"\n"+refs)


if __name__=="__main__":
    root=Path(__file__).resolve().parents[1]
    src=(root / "build-probe/generated_spu" / IMAGES["collide"][0] / "spu_recomp.c").read_text()
    out=root / ".local/hk-collision"
    out.mkdir(exist_ok=True,parents=True)
    generate(src)
    (out / "axes.inc").write_text(reference(extract(src)))
