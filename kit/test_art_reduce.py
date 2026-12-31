"""Compare the alpha-weighted mip filter with integer arithmetic."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT / ".tools/mingw/bin/clang.exe"


@unittest.skipUnless(os.name == "nt" and CC.is_file(), "Requires the kit compiler")
class ArtReduce(unittest.TestCase):
    def test_exact_rgba(self):
        code = (ROOT / "src/artpack.inc").read_text(encoding="utf-8")
        start = code.index("#if defined(__SSE2__)", code.index("static u32 tp_art_levels("))
        end = code.index("\n}", code.index("static void tp_art_reduce(", start)) + 2
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp) / "reduce.c"
            src.write_text(PREFIX + code[start:end] + CHECK, encoding="ascii")
            exe = src.with_suffix(".exe")
            subprocess.run([CC, "-std=c11", "-O3", "-msse2", "-Wall", "-Werror",
                            src, "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=10)


PREFIX = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef struct { u32 w,h; const u8 *data; u32 row_bytes,rows; } tex_level_t;
"""

CHECK = r"""
static void check(const u8 *src,u32 width,u32 height,u32 pitch){
    tex_level_t level={width,height,src,pitch,height};
    u32 w=width>1?width/2:1,h=height>1?height/2:1;
    u8 buf[4*512+2];
    memset(buf,0xcd,sizeof(buf));
    tp_art_reduce(&level,buf+1,w,h);
    assert(buf[0]==0xcd && buf[4*w*h+1]==0xcd);
    for(u32 y=0;y<h;y++)for(u32 x=0;x<w;x++){
        u32 sum[4]={0};
        for(u32 j=0;j<2;j++)for(u32 i=0;i<2;i++){
            const u8 *p=src+(height==1?0:2*y+j)*pitch+(width==1?0:2*x+i)*4;
            for(u32 k=0;k<3;k++)sum[k]+=p[k]*p[3];
            sum[3]+=p[3];
        }
        const u8 *out=buf+1+4*(y*w+x);
        for(u32 k=0;k<3;k++)assert(out[k]==(sum[3]?(sum[k]+sum[3]/2)/sum[3]:0));
        assert(out[3]==(sum[3]+2)/4);
    }
}

int main(void){
    u8 src[8193];
    u32 seed=1;
    for(u32 r=0;r<4;r++){
        _MM_SET_ROUNDING_MODE(r<<13);
        for(u32 i=0;i<sizeof(src);i++){
            seed=1664525*seed+1013904223;
            src[i]=seed>>24;
        }
        for(u32 w=1;w<=35;w++)for(u32 h=1;h<=9;h++)check(src+1,w,h,4*w+7);
        /* Zero-weight lanes beside nonzero and fully opaque lanes. */
        for(u32 i=0;i<16;i++)src[4*i+4]=(u8)((i%8<2)?0:(i%8<4)?255:i);
        check(src+1,8,2,32);
        /* Split each possible alpha sum across two rows. Adjacent red
           and green values straddle a rounding boundary or tie exactly. */
        for(u32 a=0;a<=1020;a++){
            for(u32 y=0;y<2;y++)for(u32 x=0;x<512;x++){
                u32 row=(a+y)/2;
                u8 *p=src+1+4*(512*y+x);
                p[0]=(u8)(x/2+y);
                p[1]=(u8)(x/2+1-y);
                p[3]=(u8)((row+(x&1))/2);
            }
            check(src+1,512,2,2048);
        }
    }
}
"""
