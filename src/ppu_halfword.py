"""Fold only reviewed integer lane operations, keeping loads and stores in place."""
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


def transform(source):
    if source.count("vmx_vcmpgtuh(") != 8:
        return source
    lines = source.split("\n")
    seen = set()
    for i, line in enumerate(lines):
        if "vmx_vcmpgtuh(" not in line:
            continue
        key = hashlib.sha256("\n".join(lines[i:i+5]).encode()).hexdigest()
        if key not in LAYOUTS or key in seen:
            return source
        seen.add(key)
        x, other, subtract = LAYOUTS[key]
        lines[i:i+5] = [
            f"        tp_half::adjust<{str(subtract).lower()}>(&ctx->vr[{x}], &ctx->vr[0], "
            f"&ctx->vr[{other}], &ctx->vr[11], &ctx->vr[12], &ctx->vr[10]);", "", "", "", ""
        ]
    if seen != LAYOUTS.keys():
        return source
    return '#include "' + Path(__file__).with_suffix('.h').resolve().as_posix() + '"\n' + "\n".join(lines)


if __name__ == "__main__":
    folder, output = map(Path, sys.argv[1:])
    path = folder/"ppu_recomp_042.cpp"
    if path.is_file():
        source = path.read_text(encoding="utf-8")
        result = transform(source)
        if result != source:
            if not output.exists() or output.read_text(encoding="utf-8") != result:
                output.write_text(result, encoding="utf-8", newline="\n")
            print("042")
