"""Prepare a private Havok polling trial in .local/hk-sync.

python -B probe/hk_sync_variant.py --prepare
From build-probe, after refreshing chain_stage.ninja and its stage executable,
use ninja -f ../.local/hk-sync/variant.ninja -j 2 TPHavokProbe.exe.
This script never invokes the compiler, build system or game.

Use TP_HK_SYNC=0 (control), 8, 32 or 128 on a benchmark replay. The
optional TP_HK_SYNC_TRACE=1 records per-thread prefix counters. Keep
TP_HAVOK_ACK unset for original lock ordering, or independently select
the earlier TP_HAVOK_ACK=1 empty-mask experiment for both sides.
"""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path

import havok_ack
from havok_codegen import IMAGES
from havok_store import replace


HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BUILD = ROOT / "build-probe"
OUT = ROOT / ".local/hk-sync"


def extract(text, start, end, digest):
    i = text.index(start)
    result = text[i:text.index(end, i)]
    if sha256(result.encode()).hexdigest() != digest:
        raise ValueError(f"Review changed source at {start}")
    return result


def sources():
    for name, (image, expected) in IMAGES.items():
        lifted = (BUILD / "generated_spu" / image / "spu_recomp.c").read_text()
        if sha256(lifted.encode()).hexdigest() != expected:
            raise ValueError(f"Review changed {name} wait loops")
    coh = (ROOT / "ps3recomp/runtime/spu/spu_coherency.c").read_text(encoding="utf-8")
    lock = extract(coh, "static volatile long g_lockline = 0;", "#elif defined(_WIN32)",
                   "c750e20c74a90de842a9e3fc5cc00a0864976ebf057cf0cb869e6c1954fc391b")
    channel = (BUILD / "tp_channels.c").read_text(encoding="utf-8")
    extract(channel, "static void spu_resv_lost_poll(", "static int spu_ch_ready(",
            "06b65f610d66a0716a143d360cd6b127ddbbfe99709be8e678f1efe2b188803d")
    before = havok_ack.original(channel)
    # Keep the previous, independently gated zero-mask control. Both
    # routes enter the new helper after the final acknowledgement action.
    after = replace(before, "        spu_lockline_unlock();",
                    "        spu_lockline_unlock();\n        hk_sync_after(ctx, v);")
    after = replace(after, "    case SPU_WrEventAck:", """    case SPU_WrEventAck:
        if (tp_ack_empty(ctx, v)) { hk_sync_after(ctx, v); break; }""")
    channel = replace(channel, before, after)
    dma = (BUILD / "tp_dma.h").as_posix()
    header = (HERE / "hk_sync_poll.h").as_posix()
    anchor = "void spu_wrch(spu_context* ctx, uint32_t channel, u128 value)"
    channel = replace(channel, '#include "tp_dma.h"', f'#include "{dma}"')
    channel = replace(channel, anchor, f'#include "{header}"\n' + anchor)
    return {"channels.c": channel, "lock.inc": lock,
            "control.inc": before, "trial.inc": after}


def rules():
    rule = (BUILD / "chain_stage.ninja").read_text(encoding="utf-8")
    if ("motion_pacer.cpp.obj" in rule or rule.count("build TPEffectsProbe.exe:") != 1
            or rule.count("tp_effects.map") != 1 or rule.count("tp_channels.c.obj") != 3
            or rule.count("ps3recomp_runtime.lib") < 3):
        raise ValueError("Refresh the regular stage rules and review target names")
    rule = replace(rule, r"\build-probe\tp_channels.c ||", r"\.local\hk-sync\channels.c ||")
    rule = rule.replace("TPEffectsProbe.", "TPHavokProbe.").replace("tp_effects.map", "tp_havok.map")
    rule = rule.replace("tp_channels.c.obj", "hk_sync_channels.c.obj")
    return rule.replace("ps3recomp_runtime.lib", "tp_hk_sync_runtime.lib")


def main():
    parser = ArgumentParser(description=__doc__)
    opts = parser.add_mutually_exclusive_group()
    opts.add_argument("--prepare", action="store_true")
    opts.add_argument("--fixture", action="store_true")
    args = parser.parse_args()
    files = sources()
    if args.prepare:
        files = {"channels.c": files["channels.c"], "variant.ninja": rules()}
    if not (args.prepare or args.fixture):
        rules()
        print("Verified Havok images, channel and lock semantics, stage targets")
        return
    OUT.mkdir(exist_ok=True, parents=True)
    for name, text in files.items():
        path = OUT / name
        if not path.exists() or path.read_text(encoding="utf-8") != text:
            path.write_text(text, encoding="utf-8", newline="\n")
    print("Prepared", ", ".join(files), "under", OUT)


if __name__ == "__main__":
    main()
