"""Check the SSE prepared workspace reset with no generated data."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
C = ROOT/".tools/mingw/bin/clang.exe"


class StageReset(unittest.TestCase):
    @unittest.skipUnless(C.is_file(), "Requires the kit compiler")
    def test_dirty_runs_and_sparse_tails(self):
        source = (ROOT/"src/stage_store.inc").read_text(encoding="utf-8")
        begin = source.index("static inline void tp_sse_clear_tail(")
        body = source[begin:source.index("#ifdef TP_SSE_STORE", begin)]
        code = r"""
#include <stdint.h>
#include <string.h>
#include <immintrin.h>
""" + body + r"""
enum { N=262144-81408 };
static uint8_t a[N+64],expected[N+64];
static int check(unsigned n, unsigned offset) {
    memcpy(expected,a,sizeof a);
    memset(expected+offset,0,n);
    tp_sse_clear_tail(a+offset,n);
    return memcmp(expected,a,sizeof a)!=0;
}
int main(void) {
    const unsigned sizes[]={0,1,15,16,1023,1024,1025,2048,4095,6145,262144-106496,N};
    for (unsigned s=0;s<sizeof(sizes)/sizeof(sizes[0]);s++) {
        unsigned n=sizes[s];
        for(unsigned k=0;k<16;k++) {
            unsigned start=16+k;
            memset(a,0xa5,sizeof a);
            if(check(n,start)||check(n,start)) return 1;
            for (unsigned j=0;j<n;j+=1024) {
                if ((j/1024+k)%5<3) a[start+j]=1;
                unsigned end=j+1024<n ? j+1024:n;
                a[start+end-1]=0x80;
            }
            if(check(n,start)) return 2;
        }
    }
    for(unsigned pos=0;pos<1024;pos++) {
        for(unsigned j=0;j+pos<N;j+=1024)a[16+j+pos]=1u<<(j/1024%8);
        if(check(N,16)) return 3;
    }
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp)/"reset.c", Path(tmp)/"reset.exe"
            src.write_text(code, encoding="utf-8")
            subprocess.run([C, "-O2", "-msse4.1", "-mno-avx", src, "-o", exe], check=True)
            subprocess.run([exe], check=True)
