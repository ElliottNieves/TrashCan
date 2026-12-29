"""Generate only private, prefixed entry points in the ignored build directory."""
from pathlib import Path
import re
import sys

root = Path(sys.argv[1]).resolve()
out = root / "tp_cpu"
out.mkdir(exist_ok=True)
spus = root / "generated_spu"


def write(path, text):
    if not path.exists() or path.read_text() != text:
        path.write_text(text)


registry = (spus / "spu_workloads.c").read_text()
prefix = re.compile(r"\bspu_([a-f0-9]{64})_spu_")
pre, main = registry.split("void spu_register_all(void)")
main, ctor = main.split("/* Auto-register at startup", 1)
ctor = "/* Auto-register at startup"+ctor
if ctor.count("spu_register_all();") != 1:
    raise ValueError("check the generated startup constructor")
if "spu_begin_image(" not in main:
    raise ValueError("SPU registry format changed")
ids = sorted(set(prefix.findall(pre)))
if not ids or set(ids) != set(prefix.findall(main)):
    raise ValueError("incomplete SPU declarations")
# Renaming through macros also prefixes the header's forward declarations,
# local jump tables and tail calls. Fingerprint labels and IDs stay original.
for digest in ids:
    image = "spu_" + digest
    code = (spus / image / "spu_recomp.h").read_text()
    names = sorted(set(re.findall(r"\b" + image + r"_spu_\w+", code)))
    reg = image + "_spu_recomp_register"
    if reg not in names:
        names.append(reg)
    if len(names) < 2:
        raise ValueError("missing entry names in " + image)
    write(out / (image+".h"), "".join(f"#define {n} tp_sse_{n}\n" for n in names))

def renamed(code):
    return prefix.sub(lambda m:"tp_sse_"+m.group(), code)

decl = "\n".join(renamed(line) for line in pre.splitlines() if prefix.search(line))
# Register exactly one family for both direct and indirect dispatch.
write(out/"register.c", pre + '\n#include "cpu_dispatch.h"\n#include <stdio.h>\n' + decl +
      "\nstatic void register_sse(void)" + renamed(main) +
      "\nstatic void register_fast(void)" + main +
      '\nvoid spu_register_all(void){\n    tp_select_cpu();\n'
      '    fprintf(stderr,"[tp-cpu] %s, %d SPU images\\n",tp_fast_cpu?"AVX2+FMA":"SSE4.1",'+str(len(ids))+');\n'
      '    if(tp_fast_cpu) register_fast(); else register_sse();\n}\n'+ctor)
print(len(ids))
