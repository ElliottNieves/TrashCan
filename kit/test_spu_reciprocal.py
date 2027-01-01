"""Compare SSE4.1 integer estimates against the upstream reference."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
C = ROOT/".tools/mingw/bin/clang.exe"


class ReciprocalTests(unittest.TestCase):
    @unittest.skipUnless(C.is_file(), "Requires the kit compiler")
    def test_table_underflow_sign_and_borrow(self):
        code = r"""
#include "spu_helpers.h"
#include "spu_reciprocal.h"
int main(void) {
    uint32_t seed=72;
    unsigned original=_mm_getcsr();
    for (unsigned i=0;i<262144;i++) {
        u128 a,b;
        for (unsigned k=0;k<4;k++) {
            unsigned t=i*4+k;
            seed=seed*1664525+1013904223;
            a._u32[k]=(t<<18)|(seed&0x3ffff);
            seed=seed*1664525+1013904223;
            b._u32[k]=seed;
        }
        if (i<4096) {
            // All possible step sizes near an exact base crossing,
            // including a borrow from exponent one to exponent zero.
            uint32_t step=i&1023;
            for(unsigned k=0;k<4;k++) {
                a._u32[k]=(k==0?0:k==1?1:0x7ffff);
                b._u32[k]=((i>>10)<<23)|((k==3?step:0)<<10)|step;
            }
        }
        unsigned status=0x1f80u|((i&3)<<13)|(i&63);
        _mm_setcsr(status);
        u128 est=tp_recip_estimate(a),ref=spu_frest_ref(a);
        if(memcmp(&est,&ref,16))return 1;
        u128 x=tp_fraction_interpolate(a,est),y=spu_fi_ref(a,ref);
        if(memcmp(&x,&y,16))return 2;
        x=tp_fraction_interpolate(a,b);y=spu_fi_ref(a,b);
        if(memcmp(&x,&y,16))return 3;
        if(_mm_getcsr()!=status)return 4;
    }
    _mm_setcsr(original);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp)/"recip.c", Path(tmp)/"recip.exe"
            src.write_text(code, encoding="utf-8")
            subprocess.run([C, "-O2", "-fms-extensions", "-msse4.1", "-mno-avx", "-fwrapv",
                            "-I", ROOT/"ps3recomp/runtime/spu", "-I", ROOT/"ps3recomp/include",
                            "-I", ROOT/"src", src, "-o", exe], check=True)
            subprocess.run([exe], check=True)
