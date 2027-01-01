"""Fold reviewed integer lane operations and keep raw VM accesses in order."""
import hashlib
from pathlib import Path
import sys


# Each five-line sequence writes the same three guest registers in all four
# translations. There are no memory operations or updates to CR6 or VSCR.
# Values register, second comparison register, subtract instead of add.
LAYOUTS = {
    "de8139202139b5292e4cbff845993078a40a6625931d24d8c46c2dfbe95b4eea": (13, 1, False),
    "1cb2dc0b9a6a8d377cdc77bbda256d221337b59897dbc6368109bea8c469f278": (13, 1, True),
    "119b9de6150a76aca64e1889878170b4476e9e607d798f9c9d857e4a7a888474": (1, 13, False),
    "f11aca81b285537cc95a1c148f51d2497c7585ccea75528291d5fa13f2ed2dd4": (1, 13, True),
}


# Two loops use identical raw VM helpers across the four bases. Their labels
# vary by region. Pin everything else, including the branch, CR and operands.
LOOPS = {
    "55805f22cbc8475307277ebe2abcaddd85c4247be9d26c2205dfaddfbb1ceeb2": 10,
    "4b33c96f10e77137db206689f6b2563cf41766050e2464dec083fda575ad6167": 7,
}
RAW_VM = "75bcdbb203d1e67fd29813d43ec523822d7c7469bc58c2ff172ddf74b8e5a55b"


def checked_raw_vm(header):
    begin = header.find("#define VM_RAW_LD")
    end = header.find("extern int      vm_inline_ok;", begin)
    return 0 <= begin < end and hashlib.sha256(header[begin:end].encode()).hexdigest() == RAW_VM


def local_loop(label, reg, subtract, compare):
    # The reviewed helpers have no callbacks. Keep each pair of 64-bit reads
    # and writes, including their unaligned memcpy path. Only the last block's
    # registers survive. The cursor advances in 64 bits but the guest branches
    # on its low word, even when the addition wraps.
    return f"""{label}:
    {{
        const ppu_vr lo=ctx->vr[11], hi=ctx->vr[12], enable=ctx->vr[10];
        ppu_vr value, mask, second;
        uint64_t cursor=ctx->gpr[{reg}];
        const uint32_t limit=uint32_t(ctx->gpr[0]);
        uint32_t addr;
        do {{
            addr=uint32_t(cursor);
            cursor+=16;
            vm_raw_ld16(&value,addr & ~15u);
            tp_half::adjust<{str(subtract).lower()}>(&value,&mask,&second,&lo,&hi,&enable);
            vm_raw_st16(addr & ~15u,&value);
        }} while (limit>uint32_t(cursor));
        ctx->gpr[9]=addr;
        ctx->gpr[{reg}]=cursor;
{compare}
        ctx->vr[0]=mask;
        ctx->vr[1]=value;
        ctx->vr[13]=second;
    }}"""


def transform(source, header=""):
    if source.count("vmx_vcmpgtuh(") != 8:
        return source
    lines = source.split("\n")
    seen = set()
    raw_vm = checked_raw_vm(header)
    loops = []
    for i, line in enumerate(lines):
        if "vmx_vcmpgtuh(" not in line:
            continue
        key = hashlib.sha256("\n".join(lines[i:i+5]).encode()).hexdigest()
        if key not in LAYOUTS or key in seen:
            return source
        seen.add(key)
        x, other, subtract = LAYOUTS[key]
        if raw_vm and x == 1 and i >= 5 and lines[i-5].startswith("loc_"):
            label = lines[i-5].removesuffix(":")
            block = "\n".join(lines[i-5:i+7]).replace(label, "entry")
            reg = LOOPS.get(hashlib.sha256(block.encode()).hexdigest())
            if reg and source.count(label) == 2:
                loops.append((i, local_loop(label, reg, subtract, lines[i-2])))
        lines[i:i+5] = [
            f"        tp_half::adjust<{str(subtract).lower()}>(&ctx->vr[{x}], &ctx->vr[0], "
            f"&ctx->vr[{other}], &ctx->vr[11], &ctx->vr[12], &ctx->vr[10]);", "", "", "", ""
        ]
    if seen != LAYOUTS.keys():
        return source
    for i, replacement in reversed(loops):
        lines[i-5:i+7] = [replacement]
    return '#include "' + Path(__file__).with_suffix('.h').resolve().as_posix() + '"\n' + "\n".join(lines)


if __name__ == "__main__":
    folder, output = map(Path, sys.argv[1:])
    path = folder/"ppu_recomp_042.cpp"
    if path.is_file():
        source = path.read_text(encoding="utf-8")
        header = folder/"ppu_recomp.h"
        result = transform(source, header.read_text(encoding="utf-8") if header.is_file() else "")
        if result != source:
            if not output.exists() or output.read_text(encoding="utf-8") != result:
                output.write_text(result, encoding="utf-8", newline="\n")
            print("042")
