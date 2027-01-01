"""Check water/oil control masks without loading a copy of the game."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
C = ROOT/".tools/mingw/bin/clang.exe"
with patch.object(sys, "path", [str(ROOT/"src"), *sys.path]):
    import water_codegen


class WaterInsert(unittest.TestCase):
    def test_selector_lifetime(self):
        mask = "        ctx->gpr[6] = spu_cwd(ctx->gpr[4], 4);\n"
        shuffle = "        ctx->gpr[6] = spu_shufb(ctx->gpr[3], ctx->gpr[7], ctx->gpr[6]);\n"
        store = "        spu_ls_write128(ctx, 0x800, ctx->gpr[6]);\n"
        output = water_codegen.insert_masks(mask+store+shuffle+shuffle)
        self.assertIn(store, output)
        self.assertEqual(output.count("tp_insert_word("), 1)
        self.assertEqual(output.count("tp_shuffle("), 1)
        for cut in ("label:", "        drain(ctx);", "        ctx->gpr[6] = spu_il(5);",
                    "        tp_water_run(ctx->gpr, ref, fast, name);"):
            self.assertNotIn("tp_insert", water_codegen.insert_masks(mask+cut+"\n"+shuffle))
        self.assertIn("tp_insert_pair(", water_codegen.insert_masks(mask.replace("cwd","cdd")+shuffle))

    @unittest.skipUnless(C.is_file(), "Requires the kit compiler")
    def test_helpers_match_spu(self):
        code = r"""
#include "spu_helpers.h"
#include "grid_math.h"
#include "worker_math.h"
#include "water_insert.h"
int main(void) {
    uint32_t seed=127;
    for (int t=0;t<4096;t++) {
        u128 a,b,ctl;
        for(int j=0;j<4;j++) {
            seed=seed*1664525+1013904223; a._u32[j]=seed;
            seed=seed*1664525+1013904223; b._u32[j]=seed;
            seed=seed*1664525+1013904223; ctl._u32[j]=seed;
        }
        u128 x=spu_shufb(a,b,ctl),y=tp_shuffle(a,b,ctl);
        if (memcmp(&x,&y,16)) return 1;
        int offset=((t>>4)&127)-64;
        ctl._u32[0]=(ctl._u32[0]&0xfffffff0u)|(t&15);
        u128 word=spu_cwd(ctl,offset),pair=spu_cdd(ctl,offset);
        u128 w=tp_cwd(ctl,offset),p=tp_cdd(ctl,offset);
        if (memcmp(&w,&word,16)||memcmp(&p,&pair,16)) return 2;
        x=spu_shufb(a,b,word); y=tp_insert_word(a,b,w);
        if (memcmp(&x,&y,16)) return 3;
        x=spu_shufb(a,b,pair); y=tp_insert_pair(a,b,p);
        if (memcmp(&x,&y,16)) return 4;
    }
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp)/"check.c", Path(tmp)/"check.exe"
            src.write_text(code, encoding="utf-8")
            for flags in (["-mno-avx","-DTP_SSE_GRID"], ["-mavx2","-mfma"]):
                if "-mavx2" in flags and os.getenv("TP_TEST_AVX2") != "1":
                    continue
                subprocess.run([C, "-O2", "-fms-extensions", "-fwrapv", "-msse4.1", *flags,
                                "-I", ROOT/"ps3recomp/runtime/spu", "-I", ROOT/"ps3recomp/include",
                                "-I", ROOT/"src", src, "-o", exe], check=True)
                subprocess.run([exe], check=True)
