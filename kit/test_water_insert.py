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
    def test_repeat_guard(self):
        # A separate synthetic expression tests the wrapper without a game.
        rows = [(d, 'fm', f'ctx->gpr[{r}], ctx->gpr[9]',
                 f'ctx->gpr[{d}] = spu_fm(ctx->gpr[{r}], ctx->gpr[9]);')
                for d, r in zip(range(18, 27), [11, 27, 28, 18, 19, 20, 21, 22, 23])]
        with self.assertRaises(ValueError):
            water_codegen.repeat_region(rows[1:], 18)
        with self.assertRaises(ValueError):
            water_codegen.repeat_region([(18, 'fm', 'ctx->gpr[8]', '')] + rows[1:], 18)
        with self.assertRaises(ValueError):
            water_codegen.repeat_region([(18, 'ls_read128', '', '')] + rows, 18)
        code = '#include "spu_helpers.h"\n' + water_codegen.HEADER
        code += 'typedef struct { u128 gpr[128]; } registers;\n'
        for name, body in [('reference', [row[3] for row in rows]),
                           ('cached', water_codegen.repeat_region(rows, 18))]:
            code += f'void {name}(registers *ctx) {{\n' + '\n'.join(body) + '\n}\n'
        self.compile_check(code + r"""
int main(void) {
    registers a={0},b;
    int keys[]={9,11,27,28};
    for(unsigned i=0;i<4;i++)for(unsigned j=0;j<4;j++)
        a.gpr[keys[i]]._u32[j]=0x3f800000;
    for(int mode=0;mode<=2;mode++){
        tp_water_mode=mode;
        for(int i=0;i<1024;i++){
            // Change one input lane at a time, then poison every output.
            if(i%4==0)a.gpr[keys[(i>>2)&3]]._u32[(i>>4)&3]^=1<<((i>>6)%16);
            memset(a.gpr+18,i,9*sizeof(u128));
            b=a; reference(&a);cached(&b);
            if(memcmp(&a,&b,sizeof(a)) || tp_water_mode!=mode)return 1;
        }
    }
    tp_water_memo memo={0};
    u128 *dst=a.gpr+18;
    tp_water_remember(&memo,a.gpr,dst,0);
    if(!tp_water_hit(&memo,a.gpr,dst))return 2;
    unsigned csr=_mm_getcsr();
    _mm_setcsr(csr^0x2000);
    if(tp_water_hit(&memo,a.gpr,dst))return 3;
    _mm_setcsr(csr);
    for(unsigned i=0;i<4;i++)for(int j=0;j<128;j++){
        uint32_t *v=&a.gpr[keys[i]]._u32[j/32];
        *v^=1u<<(j%32);
        if(tp_water_hit(&memo,a.gpr,dst))return 4;
        *v^=1u<<(j%32);
    }
    return 0;
}
""")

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
        self.compile_check(code)

    def compile_check(self, code):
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
