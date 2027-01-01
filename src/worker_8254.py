"""Packed position conversions and four independent shifts in the 8254 worker."""
import hashlib
import re


# Pin the localized operands and the placement of the fourth input's add.
# The outer generator separately checks the complete lifted loop.
PAIR = "71f4beaa1e86d3a88f541e373f67e4ce8fc98b05cb9abf0f9222736bd9a64701"
LOGICAL = "eda903708874c6e663eabf794519988b23558935b28f7d69f8521739a7979438"
SHIFT = re.compile(r"        (v\d+) = spu_(shl|rotma|rotm)\((v\d+), (v\d+)\);")


def columns(rows):
    # Each transposed vector shares one count. The packed SSE shifts already
    # zero or sign-fill counts 32..63. Keep all input vectors live for exit.
    result = ["        {", "            __m128 x0,x1,x2,x3;"]
    for i, (_, _, src, _) in enumerate(rows[:4]):
        result.append(f"            memcpy(&x{i},&{src},16);")
    result.append("            _MM_TRANSPOSE4_PS(x0,x1,x2,x3);")
    for start in range(0, len(rows), 4):
        group = rows[start:start+4]
        result.append("            {")
        for i, (_, op, _, count) in enumerate(group):
            kind = {"shl": "sll", "rotma": "sra", "rotm": "srl"}[op]
            sign = "" if op == "shl" else "0u-"
            amount = f"_mm_cvtsi32_si128(({sign}{count}._u32[{i}])&63u)"
            shift = f"_mm_{kind}_epi32(_mm_castps_si128(x{i}),{amount})"
            result.append(f"                __m128 y{i}=_mm_castsi128_ps({shift});")
        result.append("                _MM_TRANSPOSE4_PS(y0,y1,y2,y3);")
        for i, (dst, _, _, _) in enumerate(group):
            result.append(f"                memcpy(&{dst},&y{i},16);")
        result.append("            }")
    return "\n".join(result + ["        }"])


def fixed_adds(source):
    # The caller already verifies the entire lifted loop. Check the
    # localized operands too, including intervening writes and aliases.
    kinds = {}
    rows = []
    count = 0
    for line in source.splitlines():
        m = re.fullmatch(r"        (v\d+) = (\w+)\((.*)\);", line)
        if m:
            dst, op, args = m.groups()
            if op == "tp_fa":
                if [kinds.get(v) for v in args.split(", ")] != ["tp_signed155", "tp_unsigned123"]:
                    raise ValueError("Review 8254 fixed-point operands")
                line = line.replace("tp_fa(", "tp_fixed_add(")
                count += 1
            kinds[dst] = op
        else:
            kinds.clear()
        rows.append(line)
    if count != 4:
        raise ValueError("Review 8254 fixed-point add count")
    return "\n".join(rows)


def vector_shifts(source):
    lines = source.split("\n")
    for name, size, digest in (("shl", 9, PAIR), ("rotm", 4, LOGICAL)):
        indices = [i for i, line in enumerate(lines) if f" = spu_{name}(" in line]
        if len(indices) != 4:
            raise ValueError("Review 8254 shift count")
        i = indices[0]
        block = "\n".join(lines[i:i+size])
        if hashlib.sha256(block.encode()).hexdigest() != digest:
            raise ValueError("Review 8254 shift operands")
        rows = SHIFT.findall(block)
        if digest == PAIR:
            # The interleaved add finishes the fourth input before the packed
            # shifts. Both groups read the same four vectors.
            replacement = [lines[i+2], columns(rows[::2] + rows[1::2])]
        else:
            replacement = [columns(rows)]
        lines[i:i+size] = replacement
    return "\n".join(lines)
