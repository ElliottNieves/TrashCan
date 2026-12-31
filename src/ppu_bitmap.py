"""Keep register state local while walking occupied slots during loading.

The two known translations have identical occupied paths. Their handling of
free slots differs, so that always runs in the locally generated function.
Each iteration still reads the bitmap and limit separately and in order.
Neither value is assumed stable from one slot to the next.
"""
import hashlib
import re
import sys
from pathlib import Path


# First line of the occupied path in each reviewed local translation.
LAYOUTS = {
    "466102204311831d730b5acb4794d460e3607c6927fbcced8607b9ee23c12322": 109,
    "7f3590eff3f2469e97dab43f352fca12468ce5a43ab919b34b50f101154513b8": 111,
}
MEMORY = "fc9f81ed24b6919a740c1be3535b4e00db71eefd104615b436bdfcad5c03719b"
FUNCTION = re.compile(r"^void func_(?:000789F8|00077A38)\(ppu_context\* ctx\) \{.*?^\}",
                      re.DOTALL | re.MULTILINE)


def digest(text):
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def transform(source, header):
    memory = re.search(r"^typedef struct ppu_mm .*?^static inline uint32_t vm_read32_mm.*?^\}",
                       header, re.DOTALL | re.MULTILINE)
    if not memory or digest(memory[0]) != MEMORY:
        return source
    for match in FUNCTION.finditer(source):
        occupied = LAYOUTS.get(digest(match[0]))
        if occupied:
            return source[:match.start()] + insert_loop(match[0], occupied) + source[match.end():]
    return source


def insert_loop(body, occupied):
    lines = body.splitlines()
    # The original block computes a word address and two-bit mask, reads
    # one word, then compares the masked value. Delay both CR updates until
    # they can be observed. CR0 and CR7 are independent and overwritten on
    # every occupied iteration. CR7 stays untouched on a first-slot hit.
    advance, increment = lines[occupied], lines[occupied + 2]
    limit = re.search(r"vm_read32\((.*)\);", lines[occupied + 3])[1]
    compare_mask, compare_limit = lines[59], lines[occupied + 4]
    done = lines[occupied + 6].removesuffix(":")
    address = "\n".join(lines[51:57])
    fields = ("gpr[0]", "gpr[4]", "gpr[6]", "gpr[9]", "gpr[10]", "gpr[11]", "cr")
    state = {"ctx->" + f: "tp_" + f.replace("[", "").replace("]", "") for f in fields}
    init = "\n".join(f"        auto {temp} = {reg};" for reg, temp in state.items())
    save = "\n".join(f"                {reg} = {temp};" for reg, temp in state.items())
    # On a slow word the original block recomputes the address registers
    # before its first observable read. Restore the previous comparisons
    # and index so poll callbacks see exactly the original guest state.
    loop = f"""
        bool stepped = false;
        uint64_t last_mask = 0;
        const auto load32 = [&](uint32_t ea) {{
            return __builtin_bswap32(__atomic_load_n(
                (const uint32_t*)(_mm.vb + ea), __ATOMIC_RELAXED));
        }};
        for (;;) {{
{address}
            if (!vm_mm_ok(&_mm, uint32_t(ctx->gpr[9]), 4) || ctx->gpr[9] == _mm.poll) {{
                if (stepped) {{
                    ctx->gpr[9] = last_mask;
{compare_mask}
{compare_limit}
                }}
@save
                break;
            }}
            // The two-bit field moves within one checked word for up to
            // sixteen slots. Only its address is invariant. Re-read the
            // bitmap and capacity on every step, in guest order.
            const uint32_t word = uint32_t(ctx->gpr[9]);
            unsigned left = 16 - unsigned(ctx->gpr[10] & 15u);
            #pragma clang loop unroll_count(16)
            for (;;) {{
                ctx->gpr[0] = load32(word);
                {lines[58].strip()}
                // Long occupied runs dominate scene setup. Keep their
                // fallthrough contiguous without changing either load.
                if (__builtin_expect(!ctx->gpr[9], 0)) {{
                    {compare_mask.strip()}
                    if (stepped) {compare_limit.strip()}
@save
                    goto tp_bitmap_free;
                }}
                {advance.strip()}
                {increment.strip()}
                ctx->gpr[6] = load32(cap_ea);
                if (__builtin_expect(uint32_t(ctx->gpr[6]) <= uint32_t(ctx->gpr[4]), 0)) {{
                    {compare_mask.strip()}
                    {compare_limit.strip()}
@save
                    goto {done};
                }}
                last_mask = ctx->gpr[9];
                stepped = true;
                if (!--left) break;
                ctx->gpr[10] = ctx->gpr[4] + ctx->gpr[30];
                ctx->gpr[11] = uint32_t(ctx->gpr[11] << 2);
            }}
        }}"""
    for key, value in state.items():
        loop = loop.replace(key, value)
    guard = f"""#ifndef PPU_NO_INLINE_LOADS
    if (const uint32_t cap_ea = uint32_t({limit});
        vm_mm_ok(&_mm, cap_ea, 4) && cap_ea != _mm.poll && !(cap_ea & 3u) &&
        !(ctx->gpr[5] & 3u)) {{
{init}
{loop.replace("@save", save)}
    }}
#endif"""
    return "\n".join(lines[:51] + [guard] + lines[51:61] + ["tp_bitmap_free:"] + lines[61:])


if __name__ == "__main__":
    path, header = map(Path, sys.argv[1:])
    src = path.read_text(encoding="utf-8")
    result = transform(src, header.read_text(encoding="utf-8"))
    if result != src:
        path.write_text(result, encoding="utf-8", newline="\n")
        print("Enabled checked bitmap scan")
    else:
        print("Keeping original bitmap scan")
