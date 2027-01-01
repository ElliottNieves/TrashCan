"""Draw-list prediction with no driver or game files."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
C = ROOT/".tools/mingw/bin/clang.exe"


class ChunkSize(unittest.TestCase):
    @unittest.skipUnless(C.is_file(), "Requires the kit compiler")
    def test_short_reference_and_fixed_override(self):
        code = r"""
#include "chunk_size.h"
int main(void) {
    for (unsigned draws=0;draws<4096;draws++) {
        for (int was_short=0;was_short<=1;was_short++) {
            tp_chunk_plan p={160,1,was_short,0};
            tp_chunk_finish(&p,0,1,0,3);
            if(p.limit!=(was_short?96u:160u)) return 1;
            unsigned lists=0,left=draws;
            while(left>=p.limit) {
                left-=p.limit;
                ++lists;
                p.limit=160;
            }
            tp_chunk_finish(&p,1,0,lists,left);
            if(p.limit!=160 || p.short_active) return 2;
            tp_chunk_finish(&p,0,1,0,0);
            if(p.limit!=((96<=draws && draws<160)?96u:160u))return 3;
            tp_chunk_finish(&p,0,0,0,63);
            if(p.limit!=160)return 4;
        }
    }
    for(unsigned size=0;size<=4096;size+=32) {
        tp_chunk_plan p={size,0,0,0};
        tp_chunk_finish(&p,1,0,0,135);
        tp_chunk_finish(&p,0,1,0,0);
        if(p.limit!=size || p.short_active || p.short_next)return 5;
    }
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp)/"chunks.c", Path(tmp)/"chunks.exe"
            src.write_text(code, encoding="utf-8")
            subprocess.run([C, "-O2", "-I", ROOT/"src", src, "-o", exe], check=True)
            subprocess.run([exe], check=True)
