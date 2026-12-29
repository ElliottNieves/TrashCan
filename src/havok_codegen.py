"""Emit isolated US hkpCollide/hkpIntegrate arithmetic variants and fixtures.

python -B probe/havok_codegen.py build-probe/generated_spu .local/havok-rz
Use -mavx2 -mfma -ffp-contract=off and Clang. TP_HAVOK_RZ is unset by
default, 1 runs the candidate, 2 checks both and retains reference results.
"""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
import re


IMAGES = {
    "collide": ("spu_0c92bb8e4e17483b25fb0eec8c09951cb088ee2ca76d5c32e7beb0c4f81209b1",
                "f4e4031d99369d1b3b842e103a6db898ab79fa98a7fc2be0faac53524115b398"),
    "integrate": ("spu_1c94b2612b424d7d89834d824543d9fa761218b439efdefe2936670712ddefa7",
                  "b662f266e1bfe09062048ef447bf56e4a531b8fde59be1742fca26deba107641"),
}
ARITH = {"fa", "fs", "fm", "fma", "fms", "fnms"}
# Restrict the temporary register-only rounding scope to arithmetic plus
# integer/bit operations. Deliberately stop at estimates and conversions.
REGISTER = ARITH | set("""
a ai and andbi andc andi ceq ceqi cgt cgti clgt clgti cwd fceq fcgt fsmbi
il ila ilhu iohl or orbi ori rotmai rotmi rotqby rotqbyi rotqmbi rotqmbyi
selb sf sfi shl shli shlqby shlqbyi shufb xor
""".split())
GPR = re.compile(r"ctx->gpr\[(\d+)\]")
EXPR = re.compile(r" +ctx->gpr\[(\d+)\] = spu_(\w+)\(([^;]+)\);")
PATCH = re.compile(r"spu_(fa|fs|fm|fma|fms|fnms|shufb)\(")
INCLUDE = '#include "spu_helpers.h"'


def substitute(m):
    return "tp_shuffle(" if m[1] == "shufb" else "tp_havok_" + m[1] + "(&peak,"


def register_steps(lines):
    """Build shadow registers and operations without committing guest state."""
    initialized, destinations = set(), set()
    local, steps = [], []
    for line in lines:
        m = EXPR.fullmatch(line)
        if not m:
            if line.strip() not in ("/* nop */;", "/* branch hint (ignored) */;"):
                raise ValueError("Non-register operation in arithmetic block")
            continue
        dest = int(m[1])
        for operand in map(int, GPR.findall(m[3])):
            if operand not in initialized:
                local.append(f"        u128 v{operand}=g[{operand}];")
                initialized.add(operand)
        if dest not in initialized:
            local.append(f"        u128 v{dest};")
            initialized.add(dest)
        destinations.add(dest)
        steps.append(PATCH.sub(substitute, GPR.sub(r"v\1", line)))
    return local, steps, sorted(destinations)


def checked_body(name, lines):
    local, steps, destinations = register_steps(lines)
    return [*local, "        __m128i peak=_mm_setzero_si128();",
            "        unsigned prev=tp_begin_rz();", *steps,
            "        if(__builtin_expect(tp_havok_special(peak)!=0,0)){",
            "            _mm_setcsr(0x1f80);",
            f"            ref_{name}(g);",
            "            _mm_setcsr(prev); return;",
            "        }",
            "        _mm_setcsr(prev);",
            *(f"        g[{i}]=v{i};" for i in destinations)]


def generate(kind, source, minimum=3, aggregate=False):
    image, digest = IMAGES[kind]
    if sha256(source.encode()).hexdigest() != digest:
        raise ValueError(f"Review changed {kind} code before specializing")
    if source.count(INCLUDE) != 1:
        raise ValueError("Unexpected SPU helper include")
    body, definitions, tests = [], ['#include "havok_math.h"'], []
    pending, hits = [], []
    pc = None

    def flush():
        if len(hits) < minimum:
            body.extend(pending)
        else:
            assert pc and 0 < len(hits) <= len(pending)
            first, last = hits[0], hits[-1]+1
            name = f"{kind}_{pc}_{len(tests)}"
            if len(name)>=24:
                raise ValueError("Truncated capture block identifier")
            body.extend(pending[:first])
            original = "\n".join(pending[first:last]).replace("ctx->gpr", "g")
            if "ctx" in original or "spu_ls_" in original:
                raise ValueError("Unexpected non-register expression")
            if aggregate:
                fast = checked_body(name, pending[first:last])
            else:
                candidate = PATCH.sub(lambda m: "tp_shuffle(" if m[1]=="shufb" else "tp_"+m[1]+"(",
                                      original)
                fast = ["        unsigned prev=tp_begin_rz();",
                        candidate, "        _mm_setcsr(prev);"]
            definitions.extend([
                f"static __declspec(noinline) void ref_{name}(u128 *g) {{",
                original, "}",
                f"static __declspec(noinline) void fast_{name}(u128 *g) {{",
                *fast, "}"
            ])
            body.append(f'        tp_havok_run(ctx->gpr,ref_{name},fast_{name},"{name}");')
            body.extend(pending[last:])
            tests.append((name, len(hits)))
        hits.clear()
        pending.clear()

    for line in source.splitlines():
        m = EXPR.fullmatch(line)
        if (m and m[2] in REGISTER and
                re.fullmatch(r"(?:v|0x[0-9a-fA-F]+|[0-9 ,\-])+", GPR.sub("v", m[3]))):
            if any(int(n) >= 128 for n in GPR.findall(line)):
                raise ValueError("Out of range SPU register")
            if m[2] in ARITH:
                hits.append(len(pending))
            pending.append(line)
        elif line.strip() in ("/* nop */;", "/* branch hint (ignored) */;"):
            pending.append(line)
        else:
            flush()
            if line.startswith("void " + image + "_spu_func_"):
                pc = line.split("(")[0][-5:]
            body.append(line)
    flush()
    if not tests:
        raise ValueError("No arithmetic blocks")
    # Verify no changes to control flow, channels, memory, or call boundaries.
    sensitive = re.compile(r"^.*(?:SPU_DIRECT|SPU_RET|spu_wrch\(|spu_rdch\(|spu_ls_|"
                           r"spu_drain_call|spu_indirect_branch|goto loc_|^loc_).*$", re.M)
    definitions = "\n".join(definitions)
    variant = ("\n".join(body)+"\n").replace(
        INCLUDE, INCLUDE+f'\n#define TP_HAVOK_IMAGE "{kind}"\n'+definitions)
    original = sensitive.findall(source)
    if not original or sensitive.findall(variant) != original:
        raise ValueError("Changed non-arithmetic SPU instruction")
    return variant, definitions, tests


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--kind", choices=list(IMAGES))
    parser.add_argument("--fixture", action="store_true")
    parser.add_argument("--aggregate", action="store_true",
                        help="experimental alternate all-or-nothing range guard")
    args = parser.parse_args()
    if args.out.resolve().is_relative_to(args.root.resolve()):
        parser.error("Use an output directory separate from the generated SPU sources")
    args.out.mkdir(parents=True, exist_ok=True)
    for kind in ([args.kind] if args.kind else IMAGES):
        image = IMAGES[kind][0]
        source = (args.root / image / "spu_recomp.c").read_text()
        variant, definitions, tests = generate(kind, source, aggregate=args.aggregate)
        (args.out / f"{kind}.c").write_text(variant)
        if args.fixture:
            table = "\n".join(f'    {{"{name}",ref_{name},fast_{name},{count}}},'
                              for name, count in tests)
            (args.out / f"{kind}_test.inc").write_text(
                definitions + "\nstatic const struct { const char *name; "
                "tp_havok_fn ref,fast; unsigned vectors; } ranges[]={\n"+table+"\n};\n")
        print(kind, image, "blocks", len(tests), "arithmetic", sum(n for _, n in tests))


if __name__ == "__main__":
    main()
