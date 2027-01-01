"""Compare the SSE4.1 packing shortcut with the SPU shift helper."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
C = ROOT / ".tools/mingw/bin/clang.exe"
with patch.object(sys, "path", [str(ROOT / "src"), *sys.path]):
    import worker_396c


class Packing(unittest.TestCase):
    @unittest.skipUnless(C.is_file(), "Requires the kit compiler")
    def test_sse_shifts(self):
        code = '#include "spu_helpers.h"\n#include <immintrin.h>\n'
        code += worker_396c.SSE_SHIFT + r"""
int main(void) {
    const unsigned fixed[4]={59,62,0,0};
    unsigned seed=321;
    for(int i=0;i<4096;i++) {
        u128 a,b;
        for(int j=0;j<4;j++) {
            seed=1664525u*seed+1013904223u;
            a._u32[j]=seed;
            b._u32[j]=(seed&~63u)|fixed[j];
        }
        if(!tp_396c_standard_shift(b))return 1;
        u128 ref=spu_rotm(a,b),out=tp_396c_shift(a);
        if(memcmp(&ref,&out,16))return 2;
        unsigned lane=i%4,value=(i/4)%64;
        b._u32[lane]=value;
        if(tp_396c_standard_shift(b)!=(value==fixed[lane]))return 3;
    }
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "check.c", Path(tmp) / "check.exe"
            src.write_text(code, encoding="utf-8")
            subprocess.run([C, "-O2", "-msse4.1", "-mno-avx", "-fms-extensions", "-fwrapv",
                            "-I", ROOT / "ps3recomp/runtime/spu", "-I", ROOT / "ps3recomp/include",
                            src, "-o", exe], check=True)
            subprocess.run([exe], check=True)
