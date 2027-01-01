"""Test the SPU word-shift generator independently of captured game data."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
C = ROOT/".tools/mingw/bin/clang.exe"
with patch.object(sys, "path", [str(ROOT/"src"), *sys.path]):
    import worker_8254


class Worker8254(unittest.TestCase):
    def test_fixed_add_provenance(self):
        pair = ("        v3 = tp_signed155(v1);\n"
                "        v4 = tp_unsigned123(v2);\n"
                "        v5 = tp_fa(v3, v4);\n")
        self.assertEqual(worker_8254.fixed_adds(pair*4).count("tp_fixed_add"), 4)
        for changed in (pair.replace("v3, v4", "v4, v3"),
                        pair.replace("v5 =", "v3 = spu_il(1);\n        v5 ="),
                        pair.replace("tp_signed155", "tp_unsigned155"),
                        pair.replace("        v5 =", "label:\n        v5 =")):
            with self.assertRaisesRegex(ValueError, "operands"):
                worker_8254.fixed_adds(changed+pair*3)

    @unittest.skipUnless(C.is_file(), "Requires the kit compiler")
    def test_fixed_add_bounds(self):
        code = r"""
#include "spu_helpers.h"
#define TP_SERIAL_NUMERIC 1
#include "grid_math.h"
#include "worker_math.h"
int main(void) {
    static const uint32_t edge[]={0,1,2,0x7fffffff,0x80000000,0xffffffff,0xfffffffe,
        0x00ffffff,0x01000001,0xffffff00,0xfffffeff,0x80000001};
    uint32_t seed=0x810;
    unsigned saved=tp_begin_rz();
    for (unsigned t=0;t<16384;t++) {
        u128 a,b;
        for (unsigned j=0;j<4;j++) {
            unsigned i=t*4+j;
            seed=seed*1664525+1013904223; a._u32[j]=i<144?edge[i/12]:seed;
            seed=seed*1664525+1013904223; b._u32[j]=i<144?edge[i%12]:seed;
        }
        u128 x=tp_signed155(a),y=tp_unsigned123(b);
        u128 result=tp_fixed_add(x,y),ref=tp_fa(x,y);
        if (memcmp(&ref,&result,16)) return 1;
    }
    _mm_setcsr(saved);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp)/"fixed.c", Path(tmp)/"fixed.exe"
            src.write_text(code, encoding="utf-8")
            for flags in (["-mno-avx","-DTP_SSE_GRID"], ["-mavx2","-mfma"]):
                if "-mavx2" in flags and os.getenv("TP_TEST_AVX2") != "1":
                    continue
                subprocess.run([C, "-O2", "-fms-extensions", "-msse4.1", "-ffp-model=strict",
                                *flags, "-I", ROOT/"ps3recomp/runtime/spu",
                                "-I", ROOT/"ps3recomp/include", "-I", ROOT/"src",
                                src, "-o", exe], check=True)
                subprocess.run([exe], check=True)

    def test_unreviewed_operands_rejected(self):
        with self.assertRaisesRegex(ValueError, "shift count"):
            worker_8254.vector_shifts("")
        with self.assertRaisesRegex(ValueError, "shift operands"):
            worker_8254.vector_shifts("        v0 = spu_shl(v1, v0);\n"*4)

    @unittest.skipUnless(C.is_file(), "Requires the kit compiler")
    def test_mixed_counts_and_flags(self):
        def group(op, output):
            return [(f"out[{output+i}]", op, f"input[{i}]", "count") for i in range(4)]

        pair = worker_8254.columns(group("shl", 0) + group("rotma", 4))
        logical = worker_8254.columns(group("rotm", 8))
        code = r"""
#include <immintrin.h>
#include <stdint.h>
#include <string.h>
typedef struct { uint32_t _u32[4]; } u128;
static __declspec(noinline) void run(u128 *input,u128 *out,u128 count) {
""" + pair + "\n" + logical + r"""
}
int main(void) {
    uint32_t seed=42;
    for(unsigned t=0;t<4096;t++) {
        u128 input[4],saved[4],out[12],count;
        for(unsigned i=0;i<4;i++) {
            count._u32[i]=(t+i*21u) ^ (i&1 ? 0xffffffc0u : 0);
            for(unsigned j=0;j<4;j++) {
                seed=seed*1664525u+1013904223u;
                input[i]._u32[j]=seed;
            }
        }
        memcpy(saved,input,sizeof(input));
        unsigned csr=0x1f80u|((t&3)<<13)|(t&63);
        _mm_setcsr(csr);
        run(input,out,count);
        if (_mm_getcsr()!=csr || memcmp(saved,input,sizeof(input))) return 1;
        for(unsigned i=0;i<4;i++) for(unsigned j=0;j<4;j++) {
            uint32_t v=input[i]._u32[j], l=count._u32[j]&63u, r=(0u-l)&63u;
            if(out[i]._u32[j]!=(l>=32?0:v<<l))return 2;
            if(out[i+4]._u32[j]!=(uint32_t)((int32_t)v>>(r>=32?31:r)))return 3;
            if(out[i+8]._u32[j]!=(r>=32?0:v>>r))return 4;
        }
    }
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as temp:
            src, exe = Path(temp)/"check.c", Path(temp)/"check.exe"
            src.write_text(code, encoding="utf-8")
            subprocess.run([C, "-O2", "-msse4.1", "-mno-avx", src, "-o", exe], check=True)
            subprocess.run([exe], check=True)
