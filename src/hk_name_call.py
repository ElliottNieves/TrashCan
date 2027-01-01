"""Shorten fixed trampoline calls on the PPU object lookup path.

All game source stays in the local build directory. Use the original call
body, including the stack store and both memory snapshots. Never substitute
a C library result for the guest flags or cache strings across game writes.
"""
from pathlib import Path
import hashlib
import sys

if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
import ppu_fill

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / '.local/NPUA80247/generated'
OUT = ROOT / '.local/hk-name'
def unit(n):
    return (SRC / f'ppu_recomp_{n:03}.cpp').read_text()

def function(source, name):
    start = source.index('void func_' + name + '(ppu_context* ctx) {')
    return source[start:source.index('\n}', start)+2]

def bridge():
    body = function(unit(13),'00198410')
    end=body.splitlines()[5]
    prefix=body[:body.index(end)]
    if prefix.count('\n')!=5 or prefix.count('vm_write64(')!=1:
        raise ValueError('Recheck PPU import')
    direct = prefix.replace('void func_00198410','static inline void tp_call_1836a0')
    return prefix+end+'\n}', direct+'''        g_trampoline_fn = nullptr;
        func_001836A0(ctx);
}'''

def merged():
    wrapper, direct = bridge()
    compare = function(unit(12),'001836A0')
    if (hashlib.sha256(wrapper.encode()).hexdigest()!='f8776b2bc2c0e5f73e11950dfc552d82f62b794812023520992bda49ba52c7f2'
        or hashlib.sha256(compare.encode()).hexdigest()!='e0c1f8e3948dfa2a011baf68794310112eff2f877b9803f3f9d87834c81f4f55'):
        raise ValueError('Check the lookup wrapper and target before substituting')
    # Preserve the second memory snapshot, after the stack write. Retain
    # the trampoline drain in the caller even on the abnormal exit path.
    block=direct.replace('static inline void tp_call_1836a0','static __declspec(noinline) void tp_combined_1836a0')
    return block.replace('func_001836A0(ctx);',compare[compare.index('{'):])

def fixture():
    OUT.mkdir(parents=True,exist_ok=True)
    base=unit(7)
    head=base[:base.index('static inline uint32_t ppc_rlwinm(')]
    wrapper,fast=bridge()
    target=function(unit(12),'001836A0')
    (OUT/'control.cpp').write_text(head+wrapper+'\n'+target+'\n')
    (OUT/'trial.cpp').write_text(head+fast+'\n'+merged()+'\n#include "hk_name_test.inc"\n')
    print('Calls',function(base,'000F8BB8').count('func_00198410(ctx); DRAIN_TRAMPOLINE(ctx);'))
    print('Bridge',hashlib.sha256(wrapper.encode()).hexdigest())


# Lookup unit, name import, compare target, inlined return addresses,
# digest of the caller and digest of the reachable import prefix.
# Only the first field of a few large object tables benefits from inlining.
# Keep the rest of the calls small to limit instruction cache pressure.
LAYOUTS = {
    "000F8BB8": (7, "00198410", "001836A0", ("000F91BC", "000F927C", "000F9D04"),
                 "ed19bd2be427e1c6d1db2b501449eb2fc76390f0d975555403d09105d9a2c63a",
                 "f8776b2bc2c0e5f73e11950dfc552d82f62b794812023520992bda49ba52c7f2"),
    "000FC3E8": (8, "001A62D0", "00191560", ("000FC9EC", "000FCAAC"),
                 "c2f9a5d902f10b63e09afd765221ad239d54be08f8c00adfa5768ecddc081462",
                 "2ff8b5271166ee40f94bc53c2b52fb3dbc95cc5a1bb4e7fe58c06c7a5eda401f"),
    "000F6060": (7, "00186EA8", "00170A28", ("000F675C", "000F65CC"),
                 "d92d058110643e5fea67d2c3461dc020d03ebcc0073acdeca639acc1e9d9a30f",
                 "a4c00923f923b9db058106eafb952c82ca997946123fd6539d1b4d241d3d39ef"),
    "000F5F18": (7, "00186C88", "00170808", ("000F6614", "000F6484"),
                 "ef4c55d76edf96312fd9879925a0669630de1fc1df4e09743f6b8357289d387f",
                 "4da19d33f91f0ff81c8905d84648a7fc06240a8049617feea9fb03c8ece1f259"),
}


def scan_loop(rows, call, address):
    """Split a pinned table walk at exactly the operations that may call out.

    Keep the caller's original pointer math, CR updates and loop test. In the
    raw path guest RAM is separate from the host register file, TLS and
    VM configuration. Use the same guest pointer for every access, even
    if a table or name aliases the guest stack. Leave this scope before
    any hook, changed mapping or translated continuation.
    """
    read = call - 9
    item = rows[call-6].split(" = ")[0].strip()
    empty = rows[call-4].split("goto ")[1].removesuffix(";")
    forward = rows[call-14] == empty + ":"
    step = call-13 if forward else call+5
    end = rows[call-10 if forward else call+9].split("goto ")[1].removesuffix(";")
    if (not rows[read].startswith("loc_") or rows[step-1] != empty + ":"
            or "cr_val" not in rows[step+2] or not end.startswith("loc_")):
        raise ValueError("Unexpected name scan layout")
    # Pass the post-store snapshot to the slow comparison. A failed store
    # guard must go to the real hook, even if the watch changes immediately.
    # A failed table guard hasn't read anything and can use the usual path.
    rows[read] += f"""
#if !defined(PPU_NO_INLINE_LOADS) && !defined(PPU_NO_INLINE_STORES)
    {{
        enum class Exit {{ table, call, store, compare, match, exhausted }};
        ppu_mm after;
        tp_name_entry resume;
        const auto scan=[&](ppu_context* __restrict ctx,uint8_t* __restrict guest) __attribute__((noinline)) -> Exit {{
            const uint32_t sp=uint32_t(ctx->gpr[1]+0x28);
            if((sp&7) || !vm_mm_ok(&_mm,sp,8)) return Exit::table;
            for(;;){{
{chr(10).join(rows[read+1:read+3])}
                const uint32_t table=uint32_t(ctx->gpr[9]);
                if(__builtin_expect((table&3) || table==_mm.poll || !vm_mm_ok(&_mm,table,4),0))
                    return Exit::table;
                {item}=__builtin_bswap32(__atomic_load_n((const uint32_t*)(guest+table),__ATOMIC_RELAXED));
{rows[call-5]}
                if(__builtin_expect({item}!=0,1)){{
{chr(10).join(rows[call-3:call])}
                    ctx->lr=0x{address};
                    const auto store=ppu_mm_take();
                    if(__builtin_expect(store.vb!=guest,0)) return Exit::call;
                    if(__builtin_expect(!vm_mm_st_ok(&store,sp,8),0)) return Exit::store;
                    __atomic_store_n((uint64_t*)(guest+sp),__builtin_bswap64(ctx->gpr[2]),__ATOMIC_RELAXED);
                    tp_name_adjust(ctx);
                    auto snapshot=ppu_mm_take();
                    if(__builtin_expect(snapshot.vb!=guest,0)){{
                        after=snapshot; resume=tp_name_entry::start; return Exit::compare;
                    }}
                    snapshot.vb=guest;
                    const auto entry=tp_name_prefix(ctx,snapshot);
                    if(__builtin_expect(entry!=tp_name_entry::done,0)){{
                        after=snapshot; resume=entry; return Exit::compare;
                    }}
                    ctx->gpr[2]=__builtin_bswap64(__atomic_load_n((const uint64_t*)(guest+sp),__ATOMIC_RELAXED));
                    if(__builtin_expect(!ctx->gpr[3],0)) return Exit::match;
                }}
{chr(10).join(rows[step:step+3])}
                if((ctx->cr>>1)&1) return Exit::exhausted;
            }}
        }};
        switch(scan(ctx,_mm.vb)){{
        case Exit::table: break;
        case Exit::call:
            tp_name_call(ctx);
            goto tp_drain_{address};
        case Exit::store:
            (vm_write64)(ctx->gpr[1]+0x28,ctx->gpr[2]);
            tp_name_adjust(ctx);
            tp_name_compare(ctx);
            goto tp_drain_{address};
        case Exit::compare:
            tp_name_rest(ctx,after,resume);
            goto tp_drain_{address};
        case Exit::match: goto tp_check_{address};
        case Exit::exhausted: goto {end};
        }}
    }}
#endif"""
    rows[call] = rows[call].replace(" DRAIN_TRAMPOLINE", f"\ntp_drain_{address}:\n        DRAIN_TRAMPOLINE")
    rows[call+1] += f"\ntp_check_{address}:"


def lookup(folder):
    """Return a modified unit only if all three functions and VM helpers match."""
    def read(index):
        if index not in units:
            path = folder/f"ppu_recomp_{index:03}.cpp"
            units[index] = path.read_text(encoding="utf-8") if path.is_file() else ""
        return units[index]

    units = {}
    for caller, (index, entry, target, hot, caller_hash, import_hash) in LAYOUTS.items():
        source = read(index)
        if f"void func_{caller}(ppu_context* ctx) {{" not in source:
            continue
        try:
            body = function(source, caller)
            wrapper = function(read(index + 6), entry)
            compare = function(read(index + 5), target)
        except ValueError:
            return None
        lines = wrapper.splitlines()
        prefix = "\n".join(lines[:6]) + "\n}"
        if (ppu_fill.digest(body) != caller_hash or ppu_fill.digest(prefix) != import_hash
                or ppu_fill.digest(compare) != ppu_fill.NAMES[target]):
            return None
        header = (folder/"ppu_recomp.h").read_text(encoding="utf-8")
        checked = ppu_fill.transform(compare, header, outline_names=True)
        if checked == compare:
            return None
        # Keep the import's stack store and TOC adjustment before the
        # second memory snapshot, even if the store invokes a VM hook.
        direct = "\n".join(lines[:5]).replace(f"void func_{entry}", "static inline void tp_name_call")
        direct += "\n        g_trampoline_fn = nullptr;\n        func_" + target + "(ctx);\n}"
        fast = checked.replace(f"void func_{target}", "static __forceinline void tp_name_compare")
        warm = direct.replace("inline void tp_name_call", "__forceinline void tp_name_hot")
        warm = warm.replace(f"func_{target}(ctx);", "tp_name_compare(ctx);")
        adjust = "\n".join(["static __forceinline void tp_name_adjust(ppu_context* ctx) {",
                            *lines[3:5], "        g_trampoline_fn = nullptr;", "}"])
        match = f"func_{entry}(ctx); DRAIN_TRAMPOLINE(ctx);"
        modified = body.replace(match, "tp_name_call(ctx); DRAIN_TRAMPOLINE(ctx);")
        rows = modified.splitlines()
        for address in hot:
            site = f"ctx->lr = 0x{address}; tp_name_call(ctx);"
            if modified.count(site) != 1:
                return None
            call = next(i for i, line in enumerate(rows) if site in line)
            rows[call] = rows[call].replace("tp_name_call", "tp_name_hot")
            scan_loop(rows,call,address)
        return index, source.replace(body, "\n".join((direct, fast, warm, adjust, *rows)))
    return None


if __name__ == "__main__":
    import sys
    if len(sys.argv) == 1:
        fixture()
    else:
        folder, path = map(Path, sys.argv[1:])
        result = lookup(folder)
        if result:
            index, output = result
            if not path.exists() or path.read_text(encoding="utf-8") != output:
                path.write_text(output, encoding="utf-8", newline="\n")
            print(f"{index:03}")
