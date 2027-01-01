"""Pin the closed support and matrix loops to the exact lifted hkpCollide image.

Use generate(source) in place of havok_scan.generate(source) on the diagnostic
collide unit. The standalone entry point only prepares the offline fixture.
"""
from hashlib import sha256
from pathlib import Path
import re
from havok_codegen import IMAGES, INCLUDE
from havok_scan import SUPPORT_DIGEST, scan

MATRIX_DIGEST = "dd7419a0f6289e16ca0622a16d9aa8db6370578d1c441c1cf034f707b21e435f"


def split(source):
    support = scan(source)  # checks the complete collide image and 0xC1B0
    start = source.index("loc_0000E868:")
    edge = "goto loc_0000E868;"
    matrix = source[start:source.index(edge, start)+len(edge)]
    if sha256(matrix.encode()).hexdigest() != MATRIX_DIGEST:
        raise ValueError("Review changed matrix transform")
    return [("support", "C1B0", support), ("matrix", "E868", matrix)]


def eastern_parts(source):
    # The caller checks the entire image. Prove that the two closed loops
    # also match the reviewed operations after only these renamings. Keep
    # the user's original registers and labels in both fallback functions.
    for name, pc, west_pc, digest, west_digest in (
        ("support", "C480", "C1B0", "612fa1b0405f4ffed1c28b685d8672ce270dd54a22d429698dfd6c8fb04b6bec", SUPPORT_DIGEST),
        ("matrix", "EB88", "E868", "02c9b46011bc884fbca6a2cc3bb504ed0f5f224e565bc657f2905a294fa4aaa7", MATRIX_DIGEST),
    ):
        label = f"loc_0000{pc}"
        edge = f"goto {label};"
        start = source.index(label + ":")
        body = source[start:source.index(edge, start) + len(edge)]
        normalized = body.replace(label, f"loc_0000{west_pc}")
        if name == "support":
            normalized = re.sub(r"ctx->gpr\[(19|2[0-6])\]",
                                lambda m: f"ctx->gpr[{int(m[1])-1}]", normalized)
        if sha256(body.encode()).hexdigest() != digest or sha256(normalized.encode()).hexdigest() != west_digest:
            raise ValueError("Review changed regional collision " + name)
        yield name, pc, body


def emit(source, eastern=False):
    if source.count(INCLUDE) != 1:
        raise ValueError("Unexpected SPU includes")
    refs = []
    for name, pc, body in (eastern_parts(source) if eastern else split(source)):
        label = f"loc_0000{pc}"
        if source.count(label) != 2 or source.count(body) != 1:
            raise ValueError("Unexpected jump into "+name)
        refs += [f"static inline void tp_hkc_ref_{name}(spu_context *ctx) {{", body, "}"]
        source = source.replace(body, f"        tp_hkc_run_{name}(ctx);", 1)
    if eastern:
        refs.append("#define TP_HKC_EAST 1")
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
