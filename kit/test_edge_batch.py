"""Raw DEFLATE preparation checks with synthetic, locally generated records."""
from pathlib import Path
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
CXX = ROOT/".tools/mingw/bin/clang++.exe"
LIB = ROOT/"build-probe/libdeflate.dll"


def record(count):
    offset = (16 + 8 * count + 15) & ~15
    data = bytearray(offset)
    for i in range(count):
        raw = bytes([i+1]) * 65536
        # An uncompressed block in the middle must keep its sequence number.
        packed = i != 4
        if packed:
            z = zlib.compressobj(1, wbits=-15)
            block = z.compress(raw) + z.flush()
        else:
            block = raw
        struct.pack_into(">HHI", data, 16+8*i, len(block) & 65535, 0, len(data) | packed)
        data.extend(block)
        data.extend(bytes(-len(data) % 16))
    struct.pack_into(">4sHHII", data, 0, b"segs", 5, count, count * 65536, len(data))
    return data


@unittest.skipUnless(os.name == "nt" and CXX.is_file() and LIB.is_file(), "Requires Windows kit tools")
class EdgeBatchTest(unittest.TestCase):
    def test_record_order_bounds_and_mutation(self):
        with tempfile.TemporaryDirectory() as temp:
            folder=Path(temp)
            source=folder/"batch.cpp"
            exe=source.with_suffix(".exe")
            source.write_text(FIXTURE, encoding="ascii")
            shutil.copyfile(LIB,folder/LIB.name)
            (folder/"input").write_bytes(record(19))
            subprocess.run([CXX, "-std=c++20", "-Wall", "-Werror", "-O2", "-I", ROOT/"src",
                            source,"-static","-o",exe], check=True)
            subprocess.run([exe],cwd=folder,check=True,timeout=10)


FIXTURE = r"""
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
static uint8_t arena[1<<20],*vm_base=arena;
static uint32_t ppu_vm_size=sizeof(arena);
int stbi_zlib_decode_noheader_buffer(char*,int,const char*,int){return -1;}
#include "edge_inflate.h"
int main(){
    constexpr uint32_t start=0x10000;
    auto *h=arena+start;
    FILE *file=fopen("input","rb");
    assert(file);
    const auto length=fread(h,1,sizeof(arena)-start,file);
    fclose(file);
    EdgeBatch b;
    b.init();
    assert(b.decoder.state);
    if(!b.blocks)b.blocks=new EdgeBatch::Block[EdgeBatch::capacity];
    auto src=[&](unsigned i){return start+(b.be32(h+20+8*i)&~1u);};
    auto bytes=[&](unsigned i){return b.blockSize(h+16+8*i);};
    auto get=[&](unsigned i){
        return b.lookup(arena,sizeof(arena),src(i),bytes(i),65536,19-i,i==0);
    };
    assert(!b.plan(arena,start+length-1,src(0),bytes(0),65536,19));
    assert(!b.plan(arena,sizeof(arena),start,bytes(0),65536,19));
    assert(!b.plan(arena,sizeof(arena),src(0),bytes(0),65536,0xffffffffu));
    h[28]^=64;
    assert(!get(0));
    h[28]^=64;
    assert(!b.lookup(arena,sizeof(arena),src(0),bytes(0),65536,19,false));
    for(unsigned i=0;i<19;i++){
        if(i==4)continue;
        auto p=get(i);
        assert(p);
        for(int j=0;j<65536;j++)assert(p[j]==int(i)+1);
    }
    assert(b.batches==3 && b.hits==18);
    assert(get(0));
    assert(!b.lookup(arena,start+length-1,src(1),bytes(1),65536,18,false));
    arena[src(1)+1]^=1;
    assert(!get(1));
    arena[src(1)+1]^=1;
    assert(get(0));
    assert(!b.lookup(arena,sizeof(arena),src(1),bytes(1)-1,65536,18,false));
    assert(get(0));
    assert(!b.lookup(arena,sizeof(arena),src(1),bytes(1),65535,18,false));
    char out[65536];
    const char *p=tp_edge_decode(out,sizeof(out),src(0),bytes(0),1,false);
    assert(p==out && out[0]==1 && out[65535]==1);
}
"""
