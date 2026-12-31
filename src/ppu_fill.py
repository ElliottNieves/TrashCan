"""Hoist invariant checks in the PPU's aligned memory fill.

Only the address range, alignment and byte order are common to the entire
block. Every individual store must recheck watch flags and reservations.
After any callback even the source GPR can change, so resume the original
translated sequence immediately after that store.
"""
import hashlib
import re
import sys
from pathlib import Path


FUNCTIONS = {
    "0018A640": "bd49490e6cdeca4b39602b9964eb57effc95f4b863ebac5da2b08ccce394f81e",
    "00198500": "805b06a23186b91a98d974b6fe6f5a09d041be4e9c782d2273ba8143e3a01622",
    "00177A78": "cb85c478a6c9ca147c1f657fd246d3929466399f3116815353536b38dd9bbf90",
    "00177C98": "99a616b039bb4eaf91a9d08866543b796d8adb59de433c233e75942682f56a9c",
}
HEADER = "b6c459578d329da8790f3e4bf03fa61dba4e2f25bb0eaf7a9bcd4a5379ce2933"


def digest(s):
    return hashlib.sha256(s.encode("utf-8")).hexdigest()


def transform(source, header):
    memory = re.search(r"^typedef struct ppu_mm .*?^static inline void vm_write64_mm.*?^\}",
                       header, re.DOTALL | re.MULTILINE)
    if not memory or digest(memory[0]) != HEADER:
        return source
    pattern = r"^void func_(" + "|".join(FUNCTIONS) + r")\(ppu_context\* ctx\) \{.*?^\}"
    for match in re.finditer(pattern, source, re.DOTALL | re.MULTILINE):
        if digest(match[0]) == FUNCTIONS[match[1]]:
            return source[:match.start()] + expand(match[0], memory[0]) + source[match.end():]
    return source


def expand(body, memory):
    # Derive the checks and store from the same reviewed header as the
    # normal path. A new VM helper revision disables this transformation.
    check = re.search(r"int vm_mm_st_ok\(.*?\n(\{.*?\n\})", memory, re.DOTALL)[1]
    check = check.replace("!__builtin_expect(vm_mm_in(m->st_span, ea, n), 1) ||", "")
    store = memory[memory.index("void vm_write64_mm("):]
    atomic = re.search(r"(__atomic_store_n\(.*?;)", store)[1].replace("m->vb", "_mm.vb")
    lines = body.splitlines()
    original = lines[30:38]
    hot = [
        "#if !defined(PPU_NO_INLINE_LOADS) && !defined(PPU_NO_INLINE_STORES)",
        "    {",
        "        const uint32_t first = uint32_t(ctx->gpr[8]);",
        "        if (__builtin_expect(!(first & 7u) && vm_mm_in(_mm.st_span, first, 64), 1)) {",
        "            auto ok = [](uint32_t ea) __attribute__((always_inline)) " + check + ";",
        "            const uint64_t be = __builtin_bswap64(ctx->gpr[9]);",
    ]
    for j, stmt in enumerate(original):
        offset = int(re.search(r"\+ (0x[0-9A-F]+),", stmt)[1], 16)
        fallback = stmt.strip().replace("vm_write64(", "(vm_write64)(")
        hot.extend([
            "            {",
            f"                const uint32_t ea = first + {offset};",
            "                if (__builtin_expect(!ok(ea), 0)) {",
            f"                    {fallback} goto tp_fill_resume_{j+1};",
            "                }",
            "                " + atomic,
            "            }",
        ])
    hot.extend(["            goto tp_fill_resume_8;", "        }", "    }", "#endif"])
    for j, stmt in enumerate(original):
        if j:
            hot.append(f"tp_fill_resume_{j}:")
        hot.append(stmt)
    return "\n".join(lines[:30] + hot + ["tp_fill_resume_8:"] + lines[38:])


if __name__ == "__main__":
    folder, output = map(Path, sys.argv[1:])
    header = (folder/"ppu_recomp.h").read_text(encoding="utf-8")
    for unit in ("012", "013"):
        path = folder/f"ppu_recomp_{unit}.cpp"
        if not path.is_file():
            continue
        source = path.read_text(encoding="utf-8")
        result = transform(source, header)
        if source != result:
            if not output.exists() or output.read_text(encoding="utf-8") != result:
                output.write_text(result, encoding="utf-8", newline="\n")
            print(unit)
            break
