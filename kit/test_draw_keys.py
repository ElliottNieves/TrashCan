"""Exercise the renderer's exact-input guards with the kit compiler and fake data."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
CC = ROOT / ".tools/mingw/bin/clang.exe"


@unittest.skipUnless(os.name == "nt" and CC.is_file(), "Requires the Windows kit compiler")
class DrawKeys(unittest.TestCase):
    def test_rewrite_seed_bounds_reference_and_mismatch(self):
        with tempfile.TemporaryDirectory() as temp:
            fixture = Path(temp)/"keys.c"
            exe = fixture.with_suffix(".exe")
            fixture.write_text(FIXTURE, encoding="ascii")
            subprocess.run([CC, "-std=c11", "-Wall", "-Werror", "-O2", "-I", ROOT/"src",
                            fixture, "-o", exe], check=True)
            env = {k:v for k,v in os.environ.items() if k not in
                   ("TP_LEGACY_DRAW_KEYS", "TP_CHECK_DRAW_KEYS")}
            run = subprocess.run([exe], env=env, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stderr)
            self.assertEqual(run.stderr.splitlines(), [
                "[tp-draw-fail] fragment key frame=1", "[tp-draw-fail] render state key frame=1"])


FIXTURE = r"""
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef struct { u32 flags[8]; } render_state_t;
static int tp_draw_reference, tp_draw_check, fp_calls, state_calls;
static u32 g_ld_frames=1;
static u64 rsx_fp_structural_hash(const u8 *p, u32 n, u64 seed) {
    ++fp_calls;
    return seed + n + (n ? p[n-1] : 0);
}
static u64 ld_hash_structural_render_state(const render_state_t *s,u64 seed) {
    ++state_calls;
    return seed + s->flags[7];
}
#include "draw_keys.inc"
int main(void) {
    u8 p[4097]={0};
    render_state_t rs={0};
    tp_keys_begin();
    assert(tp_fragment_key(p,4096,2)==4098);
    assert(tp_fragment_key(p,4096,2)==4098 && fp_calls==1);
    p[4095]=1;
    assert(tp_fragment_key(p,4096,2)==4099);
    assert(tp_fragment_key(p,4096,3)==4100);
    assert(tp_fragment_key(p,4095,3)==4098);
    assert(tp_fragment_key(p,4097,3)==4100);
    assert(tp_fragment_key(NULL,0,3)==3 && fp_calls==6);
    assert(tp_state_key(&rs,7)==7);
    assert(tp_state_key(&rs,7)==7 && state_calls==1);
    rs.flags[7]=1;
    assert(tp_state_key(&rs,7)==8 && tp_state_key(&rs,8)==9);
    tp_draw_reference=1;
    assert(tp_fragment_key(p,4095,3)==4098 && fp_calls==7);
    assert(tp_state_key(&rs,8)==9 && state_calls==4);
    tp_draw_reference=0;
    tp_draw_check=1;
    tp_keys_begin();
    assert(tp_fragment_key(p,16,1)==17);
    tp_keys.fp_key=99;
    assert(tp_fragment_key(p,16,1)==17 && tp_keys.disabled);
    assert(tp_fragment_key(p,16,1)==17 && fp_calls==10);
    tp_keys_begin();
    assert(tp_state_key(&rs,2)==3);
    tp_keys.state_key=99;
    assert(tp_state_key(&rs,2)==3 && tp_keys.disabled);
    return 0;
}
"""
