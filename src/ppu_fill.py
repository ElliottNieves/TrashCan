"""Hoist invariant checks in the PPU's aligned fill and name comparison.

Only the address range, alignment and byte order are common to the entire
block. Every individual store must recheck watch flags and reservations.
After any callback even the source GPR can change, so resume the original
translated sequence immediately after that store.
"""
import hashlib
import re
import sys
from pathlib import Path


FILLS = {
    "0018A640": "bd49490e6cdeca4b39602b9964eb57effc95f4b863ebac5da2b08ccce394f81e",
    "00198500": "805b06a23186b91a98d974b6fe6f5a09d041be4e9c782d2273ba8143e3a01622",
    "00177A78": "cb85c478a6c9ca147c1f657fd246d3929466399f3116815353536b38dd9bbf90",
    "00177C98": "99a616b039bb4eaf91a9d08866543b796d8adb59de433c233e75942682f56a9c",
}
NAMES = {
    "001836A0": "e0c1f8e3948dfa2a011baf68794310112eff2f877b9803f3f9d87834c81f4f55",
    "00191560": "ea3a748e22812787ddce79b691e0bdbd07d5608812bf6ae0cf92f146647a0aa1",
    "00170808": "f8885624b08b664be334cc040e789c93fb1d5c848cb3938bef6427546a920fcc",
    "00170A28": "7ed0954ff686ffd179dade63a151eb93a73c594817a78e5bc60c85c32d96b97a",
}
HEADER = "b6c459578d329da8790f3e4bf03fa61dba4e2f25bb0eaf7a9bcd4a5379ce2933"


def digest(s):
    return hashlib.sha256(s.encode("utf-8")).hexdigest()


def transform(source, header, *, outline_names=False):
    memory = re.search(r"^typedef struct ppu_mm .*?^static inline void vm_write64_mm.*?^\}",
                       header, re.DOTALL | re.MULTILINE)
    if not memory or digest(memory[0]) != HEADER:
        return source
    known = {**FILLS, **NAMES}
    pattern = r"^void func_(" + "|".join(known) + r")\(ppu_context\* ctx\) \{.*?^\}"
    def replace(match):
        if digest(match[0]) != known[match[1]]:
            return match[0]
        if match[1] in NAMES:
            return compare_names(match[0], outline=outline_names)
        return expand(match[0], memory[0])
    return re.sub(pattern, replace, source, flags=re.DOTALL | re.MULTILINE)


def compare_names(body, *, outline=False):
    # Almost all first-stage object names use the aligned 32-bit path.
    # Keep the original atomic word and byte reads, including their order.
    # No string or pointer survives a call. All other alignments, hooks
    # and special poll addresses still follow the normal translation.
    lines = body.splitlines()
    next_byte = lines[39].removesuffix(":")
    prefix = r"""
#ifndef PPU_NO_INLINE_LOADS
    {
        const uint64_t a=ctx->gpr[3],b=ctx->gpr[4];
        if(__builtin_expect(((a|b)&7)==4 &&
            vm_mm_ok(&_mm,uint32_t(a),4) && vm_mm_ok(&_mm,uint32_t(b),4) &&
            uint32_t(a)!=_mm.poll && uint32_t(b)!=_mm.poll,1)){
            ctx->gpr[11]=a|b;
            // Both addresses are aligned and checked above, including
            // the poll word. Only equality matters until a word is kept.
            uint32_t x=__atomic_load_n((const uint32_t*)(_mm.vb+uint32_t(a)),__ATOMIC_RELAXED);
            uint32_t y=__atomic_load_n((const uint32_t*)(_mm.vb+uint32_t(b)),__ATOMIC_RELAXED);
            const unsigned so=(ctx->xer>>31)&1;
            if(__builtin_expect(x==y,0)){
                ctx->gpr[0]=__builtin_bswap32(x);ctx->gpr[9]=__builtin_bswap32(y);
                ctx->cr=(ctx->cr&~15u)|2u|so;
                TP_WORD_EQUAL
            }
            TP_BYTES
        }
    }
#endif"""
    byte_loop = r"""
            for(unsigned i=0;i!=4;i++){
                // Both four-byte ranges have already passed vm_mm_ok.
                // Preserve even the repeated reads after the word loads.
                uint32_t x=__atomic_load_n(&_mm.vb[uint32_t(a+i)],__ATOMIC_RELAXED);
                uint32_t y=__atomic_load_n(&_mm.vb[uint32_t(b+i)],__ATOMIC_RELAXED);
                if(x!=y || !x || i==3){
                    ctx->gpr[0]=x;ctx->gpr[9]=y;
                    ctx->gpr[4]=b+i;
                    unsigned cr=(ctx->cr&~15u)|so|(x==y?2:x<y?8:4);
                    // CR6 records the left zero test only after byte 0.
                    if(i)cr=(cr&~240u)|((so|(x?4:2))<<4);
                    ctx->cr=cr;
                    if(x==y && x){
                        // Input changed between the word and byte loads.
                        // Resume the original byte loop at its back edge.
                        ctx->gpr[3]=a+i;
                        TP_NEXT_BYTE
                    }
                    ctx->gpr[3]=x==y?0:x<y?UINT64_MAX:1;
                    return;
                }
            }"""
    prefix = prefix.replace("TP_BYTES", byte_loop)
    if not outline:
        lines[67] = "tp_name_word_equal:\n" + lines[67]
        prefix = prefix.replace("TP_WORD_EQUAL", "goto tp_name_word_equal;")
        prefix = prefix.replace("TP_NEXT_BYTE", f"goto {next_byte};")
        return "\n".join([*lines[:2], prefix, *lines[2:]])

    # The object lookup inlines this prefix at several call sites. Share
    # the rest of the translation, using the same post-store VM snapshot.
    # Resume after any completed reads so a hook or a concurrent update
    # is observed in precisely the original order.
    # The first word often matches on load. Reuse the verified translation
    # for its zero-byte test, register writes and continuation. The next
    # pair reads right then left. Check both before either read so a hook
    # can always resume at the original pair without repeating a load.
    next_word = lines[81].removesuffix(":")
    resume = """enum class tp_name_entry { start, next_word, next_byte, done };
static __declspec(noinline) void tp_name_rest(ppu_context* ctx, const ppu_mm& _mm, tp_name_entry entry) {
    if(entry==tp_name_entry::next_word) goto """ + next_word + """;
    if(entry==tp_name_entry::next_byte) goto """ + next_byte + ";"
    words = "\n".join([
        "static __declspec(noinline) tp_name_entry tp_name_words(ppu_context* ctx,const ppu_mm& _mm) {",
        *lines[67:82], r"""
        {
            const uint32_t a=uint32_t(ctx->gpr[3]+4),b=uint32_t(ctx->gpr[4]+4);
            if(__builtin_expect(!vm_mm_ok(&_mm,a,4) || !vm_mm_ok(&_mm,b,4)
                    || a==_mm.poll || b==_mm.poll,0))return tp_name_entry::next_word;
            ctx->gpr[11]=__builtin_bswap32(__atomic_load_n((const uint32_t*)(_mm.vb+b),__ATOMIC_RELAXED));
            ctx->gpr[4]+=4;
            ctx->gpr[10]=__builtin_bswap32(__atomic_load_n((const uint32_t*)(_mm.vb+a),__ATOMIC_RELAXED));
            ctx->gpr[3]+=4;
        }""", *lines[84:93], r"""
        {
            const uint64_t a=ctx->gpr[3],b=ctx->gpr[4];
            const unsigned so=(ctx->xer>>31)&1;""",
        byte_loop.replace("TP_NEXT_BYTE", "return tp_name_entry::next_byte;")
                 .replace("return;", "return tp_name_entry::done;"),
        "        }", *lines[54:56], "        return tp_name_entry::done;", "}"])
    prefix = prefix.replace("TP_WORD_EQUAL", "return tp_name_words(ctx,_mm);")
    prefix = prefix.replace("TP_NEXT_BYTE", "return tp_name_entry::next_byte;")
    prefix = prefix.replace("return;", "return tp_name_entry::done;")
    return "\n".join([resume, *lines[2:], words,
                      "static __forceinline tp_name_entry tp_name_prefix(ppu_context* ctx,const ppu_mm& _mm) {",
                      prefix, "    return tp_name_entry::start;", "}", *lines[:2],
                      "    const auto resume=tp_name_prefix(ctx,_mm);",
                      "    if(resume!=tp_name_entry::done) tp_name_rest(ctx,_mm,resume);", "}"])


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
        "            const uint64_t be = __builtin_bswap64(ctx->gpr[9]);",
    ]
    stores = []
    for j, stmt in enumerate(original):
        offset = int(re.search(r"\+ (0x[0-9A-F]+),", stmt)[1], 16)
        fallback = stmt.strip().replace("vm_write64(", "(vm_write64)(")
        stores.extend([
            "            {",
            f"                const uint32_t ea = first + {offset};",
            "                if (__builtin_expect(!ok(ea), 0)) {",
            f"                    {fallback} goto tp_fill_resume_{j+1};",
            "                }",
            "                " + atomic,
            "            }",
        ])
    # A 64-byte block starting at byte 0..64 of a 128-byte reservation
    # line uses one bitmap position. Cache only its index and bit mask.
    # The bitmap pointer, byte and both watches must still be read before
    # each individual store, even when a previous store used the same bit.
    bit_test = "const uint32_t line = ea >> 7; if ((bits[line >> 3] >> (line & 7)) & 1u)"
    same_line = check.replace(bit_test, "if (bits[index] & mask)")
    if same_line == check:
        raise ValueError("Review the reservation bitmap test")
    hot.extend([
        "            if ((first & 127u) > 64u) {",
        "                auto ok = [](uint32_t ea) __attribute__((always_inline)) " + check + ";",
        *("    " + line for line in stores),
        "                goto tp_fill_resume_8;",
        "            }",
        "            const uint32_t index = first >> 10;",
        "            const uint32_t mask = 1u << ((first >> 7) & 7u);",
        "            auto ok = [index,mask](uint32_t ea) __attribute__((always_inline)) " + same_line + ";",
        *stores,
        "            goto tp_fill_resume_8;", "        }", "    }", "#endif",
    ])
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
