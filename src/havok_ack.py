"""Isolate empty-mask WrEventAck in an exact copy of the current runtime."""
from hashlib import sha256
from pathlib import Path
from havok_store import replace


def original(source):
    start = source.index("    case SPU_WrEventAck:")
    text = source[start:source.index("    case SPU_WrSRR0:", start)]
    if sha256(text.encode()).hexdigest() != "8849ce95bfb0f3225a411e33258f42496b8e81a3e05c37fb7cc1a13ae311668f":
        raise ValueError("Review changed event and list-stall semantics")
    return text


def tagged(text):
    return replace(text, "    case SPU_WrEventAck:", """    case SPU_WrEventAck:
        if (tp_ack_empty(ctx, v)) break;""")


def variant(source, build):
    dma = (build / "tp_dma.h").resolve().as_posix()
    source = replace(source, '#include "tp_dma.h"', f'#include "{dma}"')
    anchor = "void spu_wrch(spu_context* ctx, uint32_t channel, u128 value)"
    header = Path(__file__).with_name("havok_ack.h").resolve().as_posix()
    source = replace(source, anchor, f'#include "{header}"\n' + anchor)
    before = original(source)
    return replace(source, before, tagged(before))


def prepare(build, files, rule):
    from havok_codegen import IMAGES
    for name, (image, expected) in IMAGES.items():
        lifted = (build / "generated_spu" / image / "spu_recomp.c").read_text()
        if sha256(lifted.encode()).hexdigest() != expected:
            raise ValueError(f"Review {name} RdEventStat / WrEventAck control flow")
    if rule.count("tp_channels.c.obj")!=3 or rule.count(r"\tp_channels.c ||")!=1 or \
            rule.count("ps3recomp_runtime.lib")<3:
        raise ValueError("Review changed channel or runtime targets")
    source = (build / "tp_channels.c").read_text(encoding="utf-8")
    files[build / "tp_havok/havok_ack.c"] = variant(source, build)
    rule = rule.replace("tp_channels.c.obj", "havok_ack.c.obj")
    rule = rule.replace(r"\tp_channels.c ||", r"\tp_havok\havok_ack.c ||")
    return rule.replace("ps3recomp_runtime.lib", "tp_havok_runtime.lib")


if __name__ == "__main__":
    import sys
    build = Path(__file__).resolve().parents[1] / "build-probe"
    out = Path(sys.argv[1])
    out.mkdir(exist_ok=True, parents=True)
    source = (build / "tp_channels.c").read_text(encoding="utf-8")
    before = original(source)
    (out / "ack-reference.inc").write_text(before)
    (out / "ack-test.inc").write_text(tagged(before))
    (out / "havok_ack.c").write_text(variant(source, build), encoding="utf-8")
