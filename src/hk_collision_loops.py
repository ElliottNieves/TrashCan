"""Pin the closed support and matrix loops to the exact lifted hkpCollide image.

Use generate(source) in place of havok_scan.generate(source) on the diagnostic
collide unit. The standalone entry point only prepares the offline fixture.
"""
from hashlib import sha256
from pathlib import Path
from havok_codegen import IMAGES, INCLUDE
from havok_scan import scan


def split(source):
    support = scan(source)  # checks the complete collide image and 0xC1B0
    start = source.index("loc_0000E868:")
    edge = "goto loc_0000E868;"
    matrix = source[start:source.index(edge, start)+len(edge)]
    if sha256(matrix.encode()).hexdigest() != "dd7419a0f6289e16ca0622a16d9aa8db6370578d1c441c1cf034f707b21e435f":
        raise ValueError("Review changed matrix transform")
    return [("support", "C1B0", support), ("matrix", "E868", matrix)]


def emit(source):
    if source.count(INCLUDE) != 1:
        raise ValueError("Unexpected SPU includes")
    refs = []
    for name, pc, body in split(source):
        label = f"loc_0000{pc}"
        if source.count(label) != 2 or source.count(body) != 1:
            raise ValueError("Unexpected jump into "+name)
        refs += [f"static inline void tp_hkc_ref_{name}(spu_context *ctx) {{", body, "}"]
        source = source.replace(body, f"        tp_hkc_run_{name}(ctx);", 1)
    refs.append('#include "hk_collision_loops.h"')
    return source, "\n".join(refs)


def generate(source):
    body, refs = emit(source)
    return body.replace(INCLUDE, INCLUDE+"\n"+refs)


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[1]
    image = root / "build-probe/generated_spu" / IMAGES["collide"][0] / "spu_recomp.c"
    out = root / ".local/hk-collision"
    out.mkdir(exist_ok=True, parents=True)
    source = image.read_text(encoding="utf-8")
    _, refs = emit(source)
    (out / "loops.inc").write_text(refs+"\n", encoding="utf-8")
