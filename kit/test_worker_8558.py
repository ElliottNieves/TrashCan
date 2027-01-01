"""Checks for the variable-selector 8558 fallback."""
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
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

    def test_sse_fallback_preserves_selectors_and_control(self):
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
        self.assertEqual(fast.count("spu_rotm("), 4)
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
        avx_fallback, _ = functions(avx)
        self.assertEqual(avx_fallback.count("spu_fi("), 2)
        self.assertEqual(avx_fallback.count("spu_rotm("), 4)
