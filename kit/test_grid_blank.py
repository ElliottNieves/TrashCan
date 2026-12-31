"""The blank-row shortcut must prove its result before any store."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe"


@unittest.skipUnless(CC.is_file(), "Requires the kit compiler")
class GridRow(unittest.TestCase):
    def test_taps_velocity_bounds_and_aliasing(self):
        math = (ROOT/"src/grid_math.h").read_text(encoding="utf-8")
        swap = math[math.index("static inline __m128i tp_swap"):math.index("static inline u128 tp_load")]
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp)/"check.c"
            exe = Path(tmp)/"check.exe"
            source.write_text("#include <immintrin.h>\n" + swap + r"""
#include <assert.h>
#include "grid_blank.h"
enum { base=0x9000, dst=0x20000, velocity=0x18000, bytes=255*16 };
static unsigned char ls[0x40000], before[sizeof ls];
static void reject(unsigned src, unsigned out, unsigned speed) {
    memcpy(before,ls,sizeof ls);
    assert(!tp_blank_row(ls,src,out,speed));
    assert(!memcmp(before,ls,sizeof ls));
}
int main(void) {
    memset(ls+dst-1,0xab,bytes+17);
    reject(base,base-16,velocity);
    reject(base,velocity+16,velocity);
    reject(0, dst, velocity);
    reject(0x3fff0,dst,velocity);
    reject(base,dst,0x3fff0);
    reject(base,0x3fff0,velocity);
    reject(base+1,dst,velocity);
    reject(base,dst+1,velocity);
    reject(base,dst,velocity+1);
    int taps[]={base-277*16,base,base+532*16-1};
    for(int i=0;i<3;i++) {
        ls[taps[i]]=1;
        reject(base,dst,velocity);
        ls[taps[i]]=0;
    }
    for(unsigned i=0;i<255*4;i++) {
        unsigned limit=(i%4<2?0x3ec00000u:0x49800000u) | ((i/4)&1 ? 0x80000000u : 0);
        unsigned be=__builtin_bswap32(limit+1);
        memcpy(ls+velocity+4*i,&be,4);
        if(i<4 || i>=255*4-4)reject(base,dst,velocity);
        be=__builtin_bswap32(limit);
        memcpy(ls+velocity+4*i,&be,4);
    }
    memcpy(before,ls,sizeof ls);
    memset(before+dst,0,bytes);
    assert(tp_blank_row(ls,base,dst,velocity));
    assert(!memcmp(before,ls,sizeof ls));
}
""", encoding="utf-8")
            subprocess.run([CC, "-O2", "-msse4.1", "-I", ROOT/"src", source, "-o", exe],
                           check=True)
            subprocess.run([exe], check=True)
