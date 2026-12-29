"""Strictly replace the generated VPERM and VSLDOI idioms in a local PPU unit."""
import re
from pathlib import Path
import sys

pattern = re.compile(r'\{ ' + ''.join(r'uint8_t\* ' + r + r' = \(uint8_t\*\)&ctx->vr\[(\d+)\]; '
                                       for r in 'abcd') +
                     re.escape('uint8_t tmp[16]; for (int i = 0; i < 16; i++) { uint8_t sel = c[i] & 0x1F; '
                               'tmp[i] = (sel < 16) ? a[sel] : b[sel - 16]; } memcpy(d, tmp, 16); }'))

shift_pattern = re.compile(
    r'\{ uint8_t tmp\[32\]; memcpy\(tmp, &ctx->vr\[(\d+)\], 16\); '
    r'memcpy\(tmp\+16, &ctx->vr\[(\d+)\], 16\); '
    r'memcpy\(&ctx->vr\[(\d+)\], tmp \+ (0|4|8|12), 16\); \}')


def replace(src):
    def one(m):
        a,b,c,d = m.groups()
        return f'tp_perm::run(&ctx->vr[{d}], &ctx->vr[{a}], &ctx->vr[{b}], &ctx->vr[{c}]);'
    return pattern.subn(one, src)


def replace_shifts(src):
    def one(m):
        a,b,d,n = m.groups()
        return f'tp_perm::sldoi<{n}>(&ctx->vr[{d}], &ctx->vr[{a}], &ctx->vr[{b}]);'
    return shift_pattern.subn(one, src)


if __name__ == '__main__':
    p = Path(sys.argv[1])
    unit = sys.argv[2] if len(sys.argv)>2 else '001'
    nperm,nshift = {'001':(111,140),'027':(284,474)}[unit]
    src = p.read_text()
    # Universal builds duplicate only the profiled function bodies. Count
    # their extra permutations separately and check both copies agree.
    for name, fast in re.findall(r"static void fast_([A-F0-9]{8})\(ppu_context\* ctx\) \{(.*?)\n\}", src, re.S):
        baseline = re.search(r"void func_" + name + r"\(ppu_context\* ctx\) \{(.*?)\n\}",src,re.S)
        if not baseline:
            raise SystemExit("Missing fallback " + name)
        for op in (pattern, shift_pattern):
            if op.findall(fast) != op.findall(baseline.group(1)):
                raise SystemExit("Mismatched CPU fallback " + name)
        nperm += len(pattern.findall(fast))
        nshift += len(shift_pattern.findall(fast))
    out,n = replace(src)
    if n != nperm or 'sel = c[i] & 0x1F' in out:
        raise SystemExit(f'Review VPERM sites in unit {unit} before rebuilding')
    out,n = replace_shifts(out)
    if n != nshift or 'uint8_t tmp[32]' in out:
        raise SystemExit(f'Review VSLDOI sites in unit {unit} before rebuilding')
    p.write_text('#include "' + Path(__file__).with_suffix('.h').resolve().as_posix() + '"\n'+out, newline='\n')
