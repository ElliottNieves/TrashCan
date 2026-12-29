"""Havok status reader. --install modifies only the title-local channel copy.

Use --fixture to assemble the Windows native checks. Use --dry-run or
--build only after refreshing the project stage build. --build replaces
the diagnostic TPHavokProbe.exe, never a normal game executable.
"""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
import os
import re
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BUILD = ROOT / "build-probe"
SCRATCH = ROOT / ".local/hk-stat"
READ = "u128 spu_rdch(spu_context* ctx, uint32_t channel)"
STOP = "    spu_honour_stop_request(ctx);"
HOOK = """
    if(channel==MFC_RdAtomicStat){
        int trial=hk_stat_try(ctx);
        if(trial){
            u128 result=spu_make_preferred_u32(ctx->atomic_stat);
            if(__builtin_expect(trial==2,0))return hk_stat_check(ctx,result);
            return result;
        }
    }"""


def once(text, anchor, new):
    if text.count(anchor) != 1:
        raise ValueError("Review changed anchor " + anchor[:65])
    return text.replace(anchor, new)


def function(text, name, digest=None):
    pos = text.index(name)
    block = text[pos:text.index("\n}", pos)+2]
    if digest and sha256(block.encode()).hexdigest() != digest:
        raise ValueError("Review changed " + name)
    return block


def sources(build=BUILD):
    src = (build / "tp_channels.c").read_text(encoding="utf-8")
    dma = (build / "tp_dma.h").read_text(encoding="utf-8")
    include = f'#include "{(HERE / "hk_stat.h").as_posix()}"\n'
    if include in src:
        src = once(once(src, include, ""), STOP + HOOK, STOP)
    function(dma, "static inline uint32_t mfc_channel_read(",
             "2634d3c94470e1ba2fe4cfa4f172f657050704c5bb388510bd16e401167bc068")
    begin = src.index("typedef struct spu_mfc_slot")
    end = src.index("/* ===", src.index("void spu_mfc_forget_range", begin))
    if sha256(src[begin:end].encode()).hexdigest() != "ae9d48eae0131edfb2bb6ce1b571157323e2728bc3344cd977f322baf9ac62a5":
        raise ValueError("Review MFC registration, private engine and generation synchronization")
    stop = function(src, "static void spu_honour_stop_request(",
                    "110b11e4d48fff85ad1fca2368b7ea6b5e24992d41fdd6067fcf94c20095408e")
    ref = function(src, READ, "bc4ab9b533887501dcdd2f8023eaecf99d2214f66c73b67043c1c39a12598655")
    trial = once(ref, STOP, STOP + HOOK)
    patched = once(src, ref, include + trial)
    if build == BUILD:
        patched = once(patched, '#include "tp_dma.h"', f'#include "{(build / "tp_dma.h").as_posix()}"')
    return patched, stop, function(src, "static int channel_is_mfc("), ref, trial


def manifest():
    rules = (BUILD / "chain_stage.ninja").read_text(encoding="utf-8")
    if "motion_pacer.cpp.obj" in rules or "TPEffectsProbe.exe" not in rules or \
            rules.count("tp_effects.map") != 1 or rules.count("tp_channels.c.obj") != 3 or \
            rules.count(r"\tp_channels.c ||") != 1 or rules.count("ps3recomp_runtime.lib") < 3:
        raise ValueError("Refresh the unmodified non-recording stage manifest")
    rules = rules.replace("TPEffectsProbe.", "TPHavokProbe.").replace("tp_effects.map", "tp_havok.map")
    rules = rules.replace("tp_channels.c.obj", "hk_stat_channels.c.obj")
    rules = rules.replace(r"\tp_channels.c ||", r"\tp_havok\hk_stat_channels.c ||")
    return rules.replace("ps3recomp_runtime.lib", "hk_stat_runtime.lib")


def save(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.write_text(text, encoding="utf-8", newline="\n")


def fixture(patched, stop, is_mfc, ref, trial):
    import test_mfc_lifetime
    test_mfc_lifetime.OUT = SCRATCH
    test_mfc_lifetime.prepare()
    original = (SCRATCH / "lifetime.c").read_text(encoding="utf-8")
    # Keep the exact channel preamble, instrumentation and MFC read. Abort
    # on any unexpected non-MFC channel rather than stubbing its semantics.
    def reader(block, name):
        last = "        return spu_make_preferred_u32(v);\n    }"
        part = block[:block.index(last)+len(last)] + "\n    abort();\n}"
        return once(part, READ, f"static __declspec(noinline) u128 {name}(spu_context* ctx, uint32_t channel)")
    code = "\n".join((
        '#define spu_halt hk_stat_fixture_halt',
        '#define spu_ch_wait(c,n,s) abort()',
        stop, is_mfc, '#include "hk_stat.h"',
        reader(ref, "stat_reference"), reader(trial, "stat_trial"),
        "#undef spu_ch_wait", "#undef spu_halt", "",
    ))
    save(SCRATCH / "readers.inc", code)
    save(SCRATCH / "hk_stat_channels.c", patched)
    entry = "int main(void) {\n    int status = lookup_main();"
    intro = ('#include "hk_stat_fixture.inc"\nint main(void) {\n    hk_stat_fixture();'
             '\n    int status = lookup_main();\n    if(!status)hk_stat_saturated();')
    save(SCRATCH / "stat.c", once(original, entry, intro))


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--timing", action="store_true", help="optional standalone read timing")
    mode = parser.add_mutually_exclusive_group(required=True)
    for option in ("check-only", "fixture", "run-fixture", "prepare-only", "dry-run", "build"):
        mode.add_argument("--"+option, action="store_true")
    mode.add_argument("--install",type=Path)
    args = parser.parse_args()
    if args.install:
        folder=args.install.resolve()
        text=sources(folder)[0]
        # Keep the local relative DMA include so fixture and variant copies
        # can select the same path as the original generated channel unit.
        save(folder/"tp_channels.c", text.replace(f'#include "{(folder / "tp_dma.h").as_posix()}"', '#include "tp_dma.h"'))
        return
    if args.run_fixture:
        clean = {k:v for k,v in os.environ.items() if not k.upper().startswith(("SPU_", "TP_"))}
        for cache in ("0", "1"):
            for option in ("0", "1", "2"):
                env = dict(clean, TP_GRID_BENCH="1", TP_REPLAY_PAD="1",
                           SPU_MFC_LOOKUP_CACHE=cache, TP_HK_STAT=option)
                if args.timing and cache=="1" and option=="1":
                    env["TP_HK_STAT_TIMING"] = "1"
                result = subprocess.run([SCRATCH / "stat.exe"], cwd=SCRATCH, env=env,
                                        text=True, capture_output=True, timeout=30)
                print(result.stdout, end="")
                if result.returncode:
                    print(result.stderr, end="")
                    result.check_returncode()
        return
    files = sources()
    if args.fixture:
        fixture(*files)
        return
    rules = manifest()
    if args.check_only:
        print("Havok atomic status source and private stage manifest checked")
        return
    save(BUILD / "tp_havok/hk_stat_channels.c", files[0])
    save(BUILD / "hk_stat.ninja", rules)
    if args.prepare_only:
        return
    cmd = ["ninja", "-f", "hk_stat.ninja", "-j", "2", "TPHavokProbe.exe"]
    plan = subprocess.check_output(cmd+["-n"], cwd=BUILD, text=True)
    print(plan[:550])
    if "no work to do" in plan:
        return
    work = [s for s in plan.splitlines() if re.match(r"^\[\d+/\d+\]", s)]
    allowed = ("hk_stat_channels.c.obj", "hk_stat_runtime.lib", "TPHavokProbe.exe")
    if not work or len(work) > 3 or not all(s.endswith(allowed) for s in work):
        raise ValueError("Unexpected build work. Refresh the stage build first.")
    if args.build:
        subprocess.run(cmd, cwd=BUILD, check=True)


if __name__ == "__main__":
    main()
