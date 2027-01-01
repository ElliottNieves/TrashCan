"""Compare original upstream texel conversion with the optimized level walk."""
import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
CC=ROOT/".tools/mingw/bin/clang.exe"
VIDEO=ROOT/"ps3recomp/libs/video"


@unittest.skipUnless(os.name=="nt" and CC.is_file() and (VIDEO/"rsx_live_draw.c").is_file(),
                     "Requires the kit compiler and ps3recomp source")
class TextureDecode(unittest.TestCase):
    def test_morton_and_linear_mips(self):
        code=(VIDEO/"rsx_live_draw.c").read_text(encoding="utf-8")
        header=(VIDEO/"rsx_dispatch.h").read_text(encoding="utf-8")
        defines=re.findall(r"^#define (?:TEX_FMT_\w+|RSX_TEX_FMT_W16Z16Y16X16_FLOAT) .*",
                           code+"\n"+header,re.M)
        reference=code[code.index("static u32 morton_index("):code.index("typedef struct { u32 w, h; const u8* data;")]
        with tempfile.TemporaryDirectory() as temp:
            src=Path(temp)/"decode.c"
            src.write_text(PREFIX+"\n".join(defines)+"\n"+reference+BODY,encoding="utf-8")
            exe=src.with_suffix(".exe")
            subprocess.run([CC,"-std=c11","-O2","-Wall","-Werror","-I",ROOT/"src",src,"-o",exe],check=True)
            subprocess.run([exe],check=True,timeout=10)


PREFIX=r"""
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
"""
BODY=r"""
#include "texture_decode.inc"
typedef struct { u32 w,h; const u8 *data; u32 row_bytes,rows; } tex_level_t;
#include "texture_linear.h"
int main(void){
    // Blocks of four rows share one row in the BC upload. A final mip
    // after an odd number of rows needs another 256 bytes of alignment.
    tex_level_t levels[3]={{256,16,NULL,512,4},{128,4,NULL,256,1},{64,2,NULL,128,1}};
    assert(tp_upload_bytes(levels,0)==0 && tp_upload_bytes(levels,1)==2048);
    assert(tp_upload_bytes(levels,2)==2304 && tp_upload_bytes(levels,3)==2816);
    levels[2].rows=UINT32_MAX;
    assert(!tp_upload_bytes(levels,3));
    levels[2].rows=0;
    assert(!tp_upload_bytes(levels,3));
    levels[2].rows=1;levels[2].row_bytes=UINT32_MAX;
    assert(!tp_upload_bytes(levels,3));
    const u32 formats[][2]={{TEX_FMT_A8R8G8B8,4},{TEX_FMT_B8,1},{TEX_FMT_G8B8,2},
        {TEX_FMT_R5G6B5,2},{TEX_FMT_A1R5G5B5,2},{TEX_FMT_A4R4G4B4,2},
        {RSX_TEX_FMT_W16Z16Y16X16_FLOAT,8}};
    const u32 remaps[]={0xaae4,0,0xffff,0x4268,0xaa1b};
    u8 src[8*128*128+20*128],dst[4*128*128+2];
    for(size_t i=0;i<sizeof(src);i++)src[i]=(u8)(i*3359+(i>>7));
    for(u32 w=1;w<=128;w++)for(u32 i=0;i<2;i++){
        const u32 remap=i?0xaa1b:0xaae4,sp=4*w+7,dp=(4*w+255)&~255u,h=23;
        assert(tp_direct_linear(w,h,sp,sp*h,remap));
        assert(!tp_direct_linear(w,h,sp,sp*h-1,remap));
        assert(!tp_direct_linear(w,h,4*w-1,sp*h,remap));
        assert(!tp_direct_linear(w,h,sp,sp*h,0));
        memset(dst,0xcd,sizeof(dst));
        tp_linear_upload(dst+1,dp,src+3,sp,w,h,remap);
        for(u32 y=0;y<h;y++){
            for(u32 x=0;x<w;x++){
                u8 ref[4];
                decode_texel(TEX_FMT_A8R8G8B8,src+3+y*sp+4*x,remap,ref);
                assert(!memcmp(dst+1+y*dp+4*x,ref,4));
            }
            for(u32 x=w*4;x<dp;x++)assert(dst[1+y*dp+x]==0xcd);
        }
        assert(dst[0]==0xcd && dst[1+dp*h]==0xcd);
    }
    for(u32 lw=0;lw<=7;lw++)for(u32 lh=0;lh<=7;lh++)
    for(int linear=0;linear<=1;linear++)for(u32 f=0;f<7;f++)for(u32 r=0;r<5;r++){
        const u32 w=1u<<lw,h=1u<<lh,b=formats[f][1],fmt=formats[f][0],pitch=w*b+13;
        memset(dst,0xcd,sizeof(dst));
        tp_decode_level(dst+1,src+1,w,h,lw,lh,pitch,b,linear,fmt,remaps[r]);
        for(u32 y=0;y<h;y++)for(u32 x=0;x<w;x++){
            u8 ref[4];
            u32 pos=linear?y*pitch+x*b:morton_index(x,y,lw,lh)*b;
            decode_texel(fmt,src+1+pos,remaps[r],ref);
            assert(!memcmp(ref,dst+1+4*(y*w+x),4));
        }
        assert(dst[0]==0xcd && dst[1+4*w*h]==0xcd);
    }
}
"""
