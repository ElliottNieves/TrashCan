"""Generate a local clone of the lifted mixer, preserving the original file.

Only specialize reviewed straight-line local-store loops with one back edge.
No DMA, channel calls, callbacks, guest instructions or external data in this
generator. Guest-derived output remains inside an ignored build directory.
"""
from hashlib import sha256
from pathlib import Path
import re
import sys

IMAGE = "spu_6b2b626a7ed1e16c3e2aa262ba1b30a44ceba33b0c557d88e9bb9d6008761081"
DIGEST = "ddd2f9cc9639a1b55164fcc2ac4ca0e3d90c9faf7d4d0c88c6550e635a21ae94"
TARGET = (0x4A9C, 0x4BF4, 0x4E50, 0x5098, 0x518C, 0x5248, 0x542C, 0x5574,
          0x562C, 0x583C, 0x58E0, 0x5ABC, 0xBCC4, 0xBF38, 0xC1A8, 0xC41C,
          0xD130, 0xD4F0)
LOOP = re.compile(r"^loc_([0-9A-F]{8}):\n([^{}]*?)^ +if (.+) goto loc_\1;$", re.M)
REG = re.compile(r"ctx->gpr\[(\d+)\]")
MATH = {"fa", "fm", "fma", "fms", "fnms", "fs"}
# On x86 fi/frest use the integer interpolation and table helpers.
PURE = MATH | set("a ai andc andi ceq ceqi cgt cgti cwx fi frest ls_read128 "
                  "ls_write128 ori rotmai rotmi rotqby rotqbyi selb sf sfi shli shufb xshw".split())


def local(s):
    return REG.sub(r"r\1", s)


def kernels(addr, raw, cond):
    reads, writes = set(), set()
    operations = []
    if not re.fullmatch(r"\(ctx->gpr\[\d+\]\._u32\[0\] == 0\)", cond):
        raise ValueError(f"Unexpected back edge in {addr:04x}")
    for line in raw.splitlines():
        line = line.strip()
        if line == "/* branch hint (ignored) */;":
            continue
        ins = re.fullmatch(r"(?:ctx->gpr\[(\d+)\] = )?spu_(\w+)\(([^;]+)\);", line)
        if not ins or ins[2] not in PURE:
            raise ValueError(f"Unexpected mixer operation in {addr:04x}")
        lhs, op, args = ins.groups()
        if (lhs is None) != (op == "ls_write128"):
            raise ValueError("Unreviewed mixer store")
        reads.update(set(REG.findall(args)) - writes)
        if lhs:
            writes.add(lhs)
        operations.append((op, line))
    reads.update(set(REG.findall(cond)) - writes)
    rz = any(op in MATH for op,_ in operations)
    code = [f"static __declspec(noinline) unsigned mix_base_{addr:x}(spu_context *ctx) {{",
            "    unsigned rounds = 0; do {", raw.rstrip(), "        ++rounds;",
            f"    }} while (TP_MIX_COND({cond}, rounds));", "    return rounds;", "}",
            f"static __declspec(noinline) unsigned mix_fast_{addr:x}(spu_context *ctx) {{"]
    for r in sorted(reads | writes, key=int):
        init = f" = ctx->gpr[{r}]" if r in reads else ""
        code.append(f"    u128 r{r}{init};")
    if rz:
        code.append("    unsigned previous = tp_begin_rz();")
    code.append("    unsigned rounds = 0; do {")
    for op, line in operations:
        if op in MATH:
            line = line.replace("spu_" + op + "(", "tp_" + op + "(")
        line = line.replace("spu_ls_read128(ctx,", "tp_load(ctx->ls,")
        line = line.replace("spu_ls_write128(ctx,", "tp_store(ctx->ls,")
        code.append("        " + local(line))
    code.extend(["        ++rounds;", f"    }} while (TP_MIX_COND({local(cond)}, rounds));"])
    if rz:
        code.append("    _mm_setcsr(previous);")
    for r in sorted(writes, key=int):
        code.append(f"    ctx->gpr[{r}] = r{r};")
    code.extend(["    return rounds;", "}"])
    return "\n".join(code)


def bind_native_mixer(source,sites=(0x5D84,0x5F4C,0x5F60,0x7158,0x5F68)):
    # Inside the digest-checked generated mixer, retain the task's original
    # request/acknowledgement sequence around the old overlay transfer.
    lines=source.splitlines(keepends=True)
    def linked(addr):
        indexes=[i for i,s in enumerate(lines) if f"spu_link(0x{addr:X})" in s]
        if len(indexes)!=1:
            raise ValueError(f"Unexpected mixer site {addr:x}")
        return indexes[0]

    start,unlock,init,call=map(linked,sites[:4])
    if not start<unlock<init<call or 'spu_indirect_branch' not in lines[call]:
        raise ValueError("Unexpected mixer call sequence")
    # Skip the load, release the original lock and return through the original epilogue.
    epilogue=lines[init+3]
    if f"SPU_DIRECT(ctx, 0x{sites[4]:X}," not in epilogue:
        raise ValueError("Missing mixer epilogue")
    lines[start]+= ''.join(lines[unlock-2:unlock+1])+epilogue
    lines[init]=''
    lines[call]=('        { extern _Thread_local int tp_audio_image_seen;\n'
                 '          extern void tp_native_atrac(unsigned char*,unsigned);\n'
                 '          tp_audio_image_seen=1;\n'
                 '          tp_native_atrac(ctx->ls,ctx->gpr[6]._u32[0]); }\n')
    return ''.join(lines)


def generate(source):
    if sha256(source.encode()).hexdigest() != DIGEST:
        raise ValueError("Unreviewed lifted mixer source")
    functions = []
    seen = []

    def replace(match):
        label, raw, cond = match.groups()
        addr = int(label, 16)
        if addr not in TARGET:
            return match[0]
        if source.count("goto loc_" + label) != 1:
            raise ValueError("Unexpected external entry at " + label)
        seen.append(addr)
        functions.append(kernels(addr, raw, cond))
        return f"        tp_run_mix(ctx, {len(seen)-1}, mix_fast_{addr:x}, mix_base_{addr:x});"

    modified = LOOP.sub(replace, source)
    if tuple(seen) != TARGET or modified.count('#include "spu_helpers.h"') != 1:
        raise ValueError("Unexpected mixer layout")
    functions.append("#define TP_MIX_FUNCTIONS(X) " + " ".join(
        f"X(0x{a:x},mix_fast_{a:x},mix_base_{a:x})" for a in TARGET))
    generated = "\n".join(functions) + "\n"
    marker = '#include "spu_helpers.h"'
    return bind_native_mixer(modified).replace(marker, marker + '\n#include "codec_mixer.h"'), generated


if __name__ == "__main__":
    folder, out = map(Path, sys.argv[1:3])
    eastern = sys.argv[3:]==["--eastern"]
    if eastern:
        IMAGE = "spu_2d7d3e93dc38cf21c36f8a907c207da4f02a47c74b3441857904aa1a32d2af6f"
    source=(folder/IMAGE/"spu_recomp.c").read_text(encoding="utf8")
    if eastern:
        if sha256(source.encode()).hexdigest()!="6906c1292b0374f63628774f05dc16a6e79eca2b31fcf785fb2393c2bc595469":
            raise ValueError("Unreviewed eastern mixer source")
        clone=bind_native_mixer(source,(0x700C,0x71D4,0x71E8,0x8198,0x71F0))
        functions=""
    else:
        clone, functions = generate(source)
    out.mkdir(parents=True, exist_ok=True)
    for filename, data in [("tp_mixer.c",clone), ("tp_mixer.inc",functions)]:
        dst = out / filename
        if not dst.exists() or dst.read_bytes() != data.encode():
            dst.write_bytes(data.encode())
    print(IMAGE)
