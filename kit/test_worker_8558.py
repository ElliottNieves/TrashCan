"""Checks for the variable-selector 8558 fallback."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
C = ROOT/".tools/mingw/bin/clang.exe"
with patch.object(sys, "path", [str(ROOT/"src"), *sys.path]):
    import worker_8558
    import worker_codegen


@patch.object(sys, "path", [str(ROOT/"src"), *sys.path])
class Worker8558(unittest.TestCase):
    def test_reject_changed_shift_inputs(self):
        with self.assertRaisesRegex(ValueError, "shift count"):
            worker_8558.variable_shifts("")
        with self.assertRaisesRegex(ValueError, "shift inputs"):
            worker_8558.variable_shifts("        v1 = spu_rotm(v2, v3);\n"*4)

    @unittest.skipUnless(C.is_file(), "Requires the kit compiler")
    def test_first_operand_and_four_shift_counts(self):
        source = r"""
#include <immintrin.h>
#include <stdint.h>
typedef union { uint8_t b[16]; uint32_t w[4]; } u128;
""" + worker_8558.FOUR_LANE + r"""
int main(void) {
    u128 a,c;
    for (unsigned j=0;j<16;j++) a.b[j]=255-j*7;
    for (unsigned i=0;i<256;i++) {
        if (i & 0x90) continue;
        for (unsigned j=0;j<16;j++) c.b[j]=(i+j)&0x6f;
        __m128i index=_mm_xor_si128(_mm_loadu_si128((const __m128i_u*)&c),_mm_set1_epi8(3));
        u128 b=tp_8558_first(a,index), s=tp_8558_shift(b);
        for (unsigned j=0;j<16;j++) if (b.b[j]!=a.b[(c.b[j]&15)^3]) return 1;
        if (s.w[0]!=(b.w[0]>>4) || s.w[1]!=(b.w[1]>>6) ||
            s.w[2]!=(b.w[2]>>4) || s.w[3]!=b.w[3]) return 2;
    }
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as temp:
            src, exe = Path(temp)/"check.c", Path(temp)/"check.exe"
            src.write_text(source, encoding="utf-8")
            subprocess.run([C, "-O2", "-msse4.1", "-mno-avx", src, "-o", exe], check=True)
            subprocess.run([exe], check=True)

    def test_fallback_preserves_selectors_and_control(self):
        path = next((ROOT/"build-probe/generated_spu").glob("spu_26c8*/spu_recomp.c"), None)
        if path is None:
            self.skipTest("No local worker translation")
        source = path.read_text(encoding="utf-8")
        sse = worker_codegen.prepare(source, sse=True)[1]
        avx = worker_codegen.prepare(source, sse=False)[1]

        def functions(text):
            entry = "static __declspec(noinline) void "
            worker = text.split(entry+"baseline_8558(", 1)[1]
            fallback, fast = worker.split(entry+"fast_8558(", 1)
            return fallback, fast.split(entry, 1)[0]

        fallback, fast = functions(sse)
        self.assertLess(sse.index("u128 tp_8558_fi("), sse.index("void baseline_8558("))
        self.assertEqual(fallback.count("tp_shuffle("), 10)
        self.assertEqual(fallback.count("tp_8558_fi("), 2)
        self.assertEqual(fallback.count("_mm_srl_epi32("), 4)
        self.assertNotIn("spu_rotm(", fallback)
        self.assertEqual(fast.count("tp_8558_shift("), 4)
        self.assertEqual(fast.count("tp_8558_first("), 4)
        self.assertIn("_mm_testz_si128(selector,_mm_set1_epi8((char)0x90))", fast)
        self.assertIn("u128 v20=ctx->gpr[20];", fallback)
        for reg in worker_8558.SSE_MASKS:
            self.assertIn(f"u128 v{reg}=ctx->gpr[{reg}];", fallback)
            self.assertIn(f"memcmp(&ctx->gpr[{reg}],m{reg},16)", fast)
        for body in (fast, fallback):
            self.assertLess(body.index("control_8558(ctx);_mm_setcsr(csr);return;"),
                            body.index("tp_begin_rz()"))
            self.assertEqual(body.count("_mm_setcsr(prev);"), 1)
        for operation in ("tp_load(", "tp_store("):
            def calls(body):
                return [line for line in body.splitlines() if operation in line]
            self.assertEqual(calls(fallback), calls(fast))
        avx_fallback, avx_fast = functions(avx)
        self.assertEqual(avx_fallback.count("tp_shuffle("), 10)
        self.assertEqual(avx_fallback.count("tp_8558_pairs("), 1)
        self.assertEqual(avx_fallback.count("spu_rotm("), 4)
        self.assertLess(avx_fast.index("control_8558(ctx);_mm_setcsr(csr);return;"),
                        avx_fast.index("baseline_8558(ctx);return;"))
