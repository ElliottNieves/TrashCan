"""Verify per-thread cached metrics and masks against Windows GDI."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
CXX=ROOT/".tools/mingw/bin/clang++.exe"


@unittest.skipUnless(os.name=="nt" and CXX.is_file(),"Requires Windows kit tools")
class FontCache(unittest.TestCase):
    def test_glyph_metrics_masks_and_cache_eviction(self):
        with tempfile.TemporaryDirectory() as temp:
            src=Path(temp)/"font.cpp"
            src.write_text(FIXTURE,encoding="ascii")
            exe=src.with_suffix(".exe")
            subprocess.run([CXX,"-std=c++17","-Wall","-Werror","-O2","-I",ROOT/"src",
                            src,"-o",exe,"-lgdi32"],check=True)
            subprocess.run([exe],check=True,timeout=10)


FIXTURE=r"""
#include <windows.h>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>
static struct {
    HDC dc=CreateCompatibleDC(nullptr);
    int size=43,width=26,current=0;
    bool italic=false,bold=false;
} face;
#include "font_cache.inc"
int main(){
    assert(face.dc);
    for(int n=0;n<4;n++){
        face.current=n&1;
        face.italic=n==2;
        face.bold=n==3;
        HFONT f=CreateFontW(-43,0,0,0,face.bold?FW_BOLD:FW_NORMAL,face.italic,
            FALSE,FALSE,DEFAULT_CHARSET,OUT_TT_PRECIS,CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY,DEFAULT_PITCH,face.current?L"Yu Gothic":L"Arial");
        HGDIOBJ old=SelectObject(face.dc,f);
        assert(f && old);
        for(unsigned i=0;i<128;i++){
            const unsigned ch=i<95?32+i:i<110?0x3041+i-95:32+(i-110);
            MAT2 m{};
            m.eM11.fract=WORD((i<110?26:21)*65536/43);
            m.eM22.value=1;
            GLYPHMETRICS metrics{};
            DWORD len=GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&metrics,0,nullptr,&m);
            NativeGlyph *g=native_glyph(ch,m,(i&1)==0);
            if(len==GDI_ERROR){assert(!g);continue;}
            assert(g && g->length==len && !std::memcmp(&metrics,&g->metric,sizeof metrics));
            std::vector<uint8_t> original(len),scratch(len+1,0xba);
            if(len){
                assert(GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&metrics,len,
                                        original.data(),&m)==len);
                for(auto &v:original)v=uint8_t((v*255+32)/64);
            }
            for(int repeat=0;repeat<2;repeat++){
                assert(native_glyph(ch,m)==g && g->copy(scratch.data()));
                assert(!len || !std::memcmp(scratch.data(),original.data(),len));
                assert(scratch[len]==0xba);
                if(len)std::memset(scratch.data(),0xff,len);
            }
            MAT2 big=m;
            big.eM11.value=SHORT(4u*m.eM11.fract>>16);
            big.eM11.fract=WORD(4u*m.eM11.fract);
            big.eM22.value=4;
            len=GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&metrics,0,nullptr,&big);
            if(len==GDI_ERROR || len>512*512)continue;
            original.assign(len,0);
            if(len){
                assert(GetGlyphOutlineW(face.dc,ch,GGO_GRAY8_BITMAP,&metrics,len,
                                        original.data(),&big)==len);
                for(auto &v:original)v=uint8_t((v*255+32)/64);
            }
            GLYPHMETRICS together{};
            assert(draw_mask(ch,big,together,scratch,512*512)==len);
            assert(!std::memcmp(&metrics,&together,sizeof metrics) && original==scratch);
        }
        SelectObject(face.dc,old);
        DeleteObject(f);
    }
    DeleteDC(face.dc);
}
"""
