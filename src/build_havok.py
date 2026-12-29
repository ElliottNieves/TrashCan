"""Prepare an isolated Stage 4 Havok executable. No production source edits.

Run with the project build environment active after chain_stage.ninja is
current. Only two additional objects are expected before the new link.
Usage: python -B probe/build_havok.py [--check-only | --prepare-only]
"""
from argparse import ArgumentParser
from pathlib import Path
import re
import subprocess

import havok_codegen


def change_unit(rule, image, kind):
    segment = rf"generated_spu\{image}\spu_recomp.c"
    obj = segment + ".obj"
    replacement = rf"tp_havok\{kind}.c"
    # Compile object, its DEP_FILE, and one link input.
    if rule.count(obj) != 3 or rule.count(segment + " ||") != 1:
        raise ValueError(f"Unexpected object count for {kind}")
    rule = rule.replace(obj, replacement + ".obj")
    rule = rule.replace(segment + " ||", replacement + " ||")
    start = rule.index(replacement + ".obj: C_COMPILER__")
    end = rule.index("\n\n", start)
    parts = rule[start:end].splitlines()
    if sum("  FLAGS = " in s and "-mavx2" in s for s in parts) != 1 or \
            sum("  INCLUDES = " in s for s in parts) != 1:
        raise ValueError("Unexpected compiler settings")
    for i, line in enumerate(parts):
        if line.startswith("  FLAGS = "):
            parts[i] += " /clang:-mfma /clang:-ffp-model=strict /D_CRT_SECURE_NO_WARNINGS"
        elif line.startswith("  INCLUDES = "):
            parts[i] += f" -I../probe -Igenerated_spu/{image}"
        elif line.startswith("  OBJECT_FILE_DIR = "):
            parts[i] = line.replace(rf"generated_spu\{image}", "tp_havok")
    return rule[:start] + "\n".join(parts) + rule[end:]


def profiled(source):
    marker = "static DWORD WINAPI spu_async_thread(LPVOID p) {"
    anchor = """    tp_record(task->tp_submitted,8,tp_image,0,tp_task_number);
    spu_async_run(task);
    tp_record(tp_begin,9,tp_image,0,tp_task_number);"""
    if source.count(marker) != 1 or source.count(anchor) != 1:
        raise ValueError("Review changed worker registration anchors")
    include = Path(__file__).resolve().with_name("havok_profile.inc").as_posix()
    source = source.replace(marker, f'#include "{include}"\n' + marker)
    return source.replace(anchor, """    tp_record(task->tp_submitted,8,tp_image,0,tp_task_number);
    tp_hk_slot tp_slot;
    int tp_profile=tp_hk_enter(&tp_slot,tp_image,tp_task_number);
    spu_async_run(task);
    if(tp_profile)tp_hk_leave(&tp_slot);
    tp_record(tp_begin,9,tp_image,0,tp_task_number);""")


def prepare(out, check_only, store=False, store_only=False, scan=False, profile=False, channels=False, ack=False):
    profile = profile or channels
    stage = (out / "chain_stage.ninja").read_text()
    if "motion_pacer.cpp.obj" in stage or "TPEffectsProbe.exe" not in stage or \
            stage.count("tp_effects.map") != 1:
        raise ValueError("Use the unmodified non-recording chain_stage.ninja")
    rule = stage.replace("TPEffectsProbe.", "TPHavokProbe.").replace("tp_effects.map", "tp_havok.map")
    files = {}
    if store or store_only or profile:
        import havok_store
        source = (out / "tp_workload.c").read_text(encoding="utf-8")
        source = profiled(source) if profile else havok_store.variant(source)
        if channels:
            import havok_channels
            rule, source = havok_channels.variant(out, rule, files, source)
            print("Tag worker phases in the PC profile")
        files[out / "tp_havok" / "havok_workload.c"] = source
        if rule.count("tp_workload.c.obj") != 3 or rule.count(r"\tp_workload.c ||") != 1 or \
                rule.count("ps3recomp_runtime.lib") < 3:
            raise ValueError("Check changed workload target")
        rule = rule.replace("tp_workload.c.obj", "havok_workload.c.obj")
        rule = rule.replace(r"\tp_workload.c ||", r"\tp_havok\havok_workload.c ||")
        rule = rule.replace("ps3recomp_runtime.lib", "tp_havok_runtime.lib")
        print("Sample stock tasks with TP_HAVOK_PROFILE=1" if profile else "Allow fresh task stores with TP_HAVOK_STORE=1")
    if ack:
        import havok_ack
        rule = havok_ack.prepare(out, files, rule)
        print("Zero-mask acknowledgement. TP_HAVOK_ACK=2 logs masks, 1 optimizes only zero.")
    for kind, (image, _) in (() if store_only or profile or ack else havok_codegen.IMAGES.items()):
        if scan and kind!="collide":
            continue
        original = (out / "generated_spu" / image / "spu_recomp.c").read_text()
        if scan:
            import havok_scan
            variant = havok_scan.generate(original)
            print("hkpCollide 0xC1B0 support scan, TP_HAVOK_SCAN=1 or 2 to check")
        else:
            variant, _, blocks = havok_codegen.generate(kind, original)
            print(f"{kind} {len(blocks)} pure arithmetic blocks")
        rule = change_unit(rule, image, kind)
        files[out / "tp_havok" / f"{kind}.c"] = variant
    files[out / "havok.ninja"] = rule
    if check_only:
        return
    (out / "tp_havok").mkdir(exist_ok=True)
    for path, text in files.items():
        if not path.exists() or path.read_text(encoding="utf-8") != text:
            path.write_text(text,encoding="utf-8")


def main():
    parser = ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check-only", action="store_true")
    mode.add_argument("--prepare-only", action="store_true")
    options = parser.add_mutually_exclusive_group()
    options.add_argument("--store", action="store_true", help="also compile the fresh local-store path")
    options.add_argument("--store-only", action="store_true", help="original SPU code, only the new local-store path")
    options.add_argument("--profile", action="store_true", help="sample unmodified SPU code, no other candidates")
    options.add_argument("--channels", action="store_true", help="as --profile plus worker channel tags")
    options.add_argument("--ack", action="store_true", help="standalone zero-mask event acknowledgement trial")
    parser.add_argument("--scan", action="store_true", help="use the 0xC1B0 collision loop only in place of broad arithmetic")
    args = parser.parse_args()
    if args.scan and (args.store_only or args.profile or args.channels or args.ack):
        parser.error("Use --scan --store to enable both")
    out = Path(__file__).resolve().parents[1] / "build-probe"
    prepare(out, args.check_only, args.store, args.store_only, args.scan, args.profile, args.channels, args.ack)
    if args.check_only or args.prepare_only:
        return
    command = ["ninja", "-f", "havok.ninja", "-j", "2", "TPHavokProbe.exe"]
    plan = subprocess.check_output(command + ["-n"], cwd=out, text=True)
    print(plan[:400])
    if "no work to do" in plan:
        return
    lines = [s for s in plan.splitlines() if re.match(r"^\[\d+/\d+\]", s)]
    allowed = (r"tp_havok\collide.c.obj", r"tp_havok\integrate.c.obj", "TPHavokProbe.exe")
    if args.store or args.store_only or args.profile or args.channels:
        allowed += ("havok_workload.c.obj", "tp_havok_runtime.lib")
    if args.channels:
        allowed += ("havok_channels.c.obj",)
    if args.ack:
        allowed += ("havok_ack.c.obj", "tp_havok_runtime.lib")
    if not lines or len(lines) > len(allowed) or not all(s.replace("/", "\\").endswith(allowed) for s in lines):
        raise ValueError("Expected only Havok objects and link. Refresh the stage build first.\n"+plan[:600])
    subprocess.run(command, cwd=out, check=True)


if __name__ == "__main__":
    main()
