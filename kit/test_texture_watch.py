"""Exercise the renderer's write tracking with real Windows page updates."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe"


@unittest.skipUnless(os.name == "nt" and CC.is_file(), "Requires Windows kit tools")
class TextureWatch(unittest.TestCase):
    def test_updates_aliases_and_fallback(self):
        with tempfile.TemporaryDirectory() as temp:
            work = Path(temp)
            c = work/"watch.c"
            c.write_text(FIXTURE, encoding="ascii")
            exe = work/"watch.exe"
            subprocess.run([CC,"-std=c11","-Wall","-Werror","-O2","-I",ROOT/"src",c,"-o",exe],check=True)
            subprocess.run([exe],cwd=work,check=True,timeout=10)


FIXTURE = r"""
#include <windows.h>
#include <stdio.h>
#include <assert.h>
#include <stdint.h>
typedef uint32_t u32;
typedef uint64_t u64;
typedef uint8_t u8;
#define MAX_TEXTURES 12
typedef struct {u32 location,offset,width,height,span;} rsx_dsp_texture;
static u32 g_ld_frames;
static u8 *source;
static int mutate;
static const u8 *guest_ptr(u32 location,u32 offset,u32 span) {return source+offset;}
static u32 texture_source_span(const rsx_dsp_texture *t){return t->span;}
static u64 tp_source_hash(const u8 *p,u32 size){
    u64 v=0;
    for(u32 i=0;i<size;i++)v=v*31+p[i];
    if(mutate)source[5]++;
    return v;
}
static u64 texture_content_hash(const rsx_dsp_texture *t,int *readable){
    *readable=1;
    return tp_source_hash(source+t->offset,t->span);
}
#include "texture.inc"

int main(void) {
    const u32 n=65536;
    u8 *arena=VirtualAlloc(NULL,0x100010000ull,MEM_RESERVE|MEM_WRITE_WATCH,PAGE_READWRITE);
    assert(arena);
    u8 *p=VirtualAlloc(arena+0xc0000000u,n*4,MEM_COMMIT,PAGE_READWRITE);
    assert(p);
    memset(p,0x53,n*4);
    tp_watch_enabled=1;
    tp_snapshot *a=tp_textures,*b=a+1;
    a->length=b->length=n;
    assert(!tp_texture_clean(a,p+3,n,0));
    assert(tp_texture_clean(a,p+3,n,0));
    // Adjacent spans can occupy the same page without sharing a byte.
    assert(!tp_texture_clean(b,p+n+3,n,0));
    assert(tp_texture_clean(b,p+n+3,n,0));
    tp_texture_clean(a,p+3,n,0);
    assert(tp_texture_clean(a,p+3,n,0));
    p[n+2]++;
    assert(!tp_texture_clean(b,p+n+3,n,0));
    assert(!tp_texture_clean(a,p+3,n,0));
    assert(tp_texture_clean(a,p+3,n,0));
    // Different mapping with the same length, then an overlapping view.
    assert(!tp_texture_clean(a,p+n,n,0));
    assert(tp_texture_clean(a,p+n,n,0));
    p[n+11]++;
    assert(!tp_texture_clean(a,p+n,n,0));
    assert(!tp_texture_clean(b,p+n+3,n,0));
    assert(!tp_texture_clean(a,p+n,n,1));
    assert(!tp_texture_clean(a,p+n,n,0));
    assert(tp_texture_clean(a,p+n,n,0));
    p[n]=1;
    assert(!tp_texture_clean(a,p+n,n,0));
    assert(tp_texture_clean(a,p+n,n,0));
    a->length=n/2;
    assert(!tp_texture_clean(a,p+n,n/2,0));
    a->length=n;
    // If a query fails, no other slot may rely on its prior clean result.
    u8 *ordinary=VirtualAlloc(NULL,n,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(ordinary);
    assert(!tp_texture_clean(a,ordinary,n,0));
    assert(!tp_watch_enabled);
    assert(!tp_texture_clean(b,p+n+3,n,0));
    tp_release_textures();
    tp_watch_enabled=tp_snapshots=tp_verify_textures=1;
    source=p;
    const u8 *upload=NULL;
    int readable;
    rsx_dsp_texture view={0,3,0,0,n};
    // Overlapping views, real byte changes and slot reuse. The debug path
    // independently checks each cached hash against the current guest bytes.
    for(unsigned i=0;i<300;i++){
        if(i%13==0)p[10+i]++;
        unsigned idx=i%4;
        view.offset=idx+((i/37)%2)*n;
        u64 actual=tp_texture_hash(idx,&view,&readable,&upload);
        assert(tp_snapshots && readable && upload && !memcmp(upload,p+view.offset,n));
        assert(actual==texture_content_hash(&view,&readable));
    }
    assert(tp_proved==300);
    // Force an unstable input across all retries, then let it settle.
    view.location=1;view.offset=0;
    mutate=1;
    tp_texture_hash(5,&view,&readable,&upload);
    assert(!upload && tp_snapshots && !tp_textures[5].length);
    mutate=0;
    tp_texture_hash(6,&view,&readable,&upload);
    assert(upload);
    g_ld_frames+=29;
    tp_texture_hash(5,&view,&readable,&upload);
    assert(!upload);
    ++g_ld_frames;
    tp_texture_hash(5,&view,&readable,&upload);
    assert(upload && !memcmp(upload,p,n));
    tp_release_textures();
    // Small synthetic budget. Do not disturb active slots when short.
    view.location=0;g_ld_frames=1;
    tp_texture_hash(0,&view,&readable,&upload);
    tp_texture_hash(0,&view,&readable,&upload);
    assert(a->watched && a->bytes && a->length==n);
    const u8 *allocation=a->bytes;
    g_ld_frames=120;
    assert(!tp_grow_copy(b,n,n) && a->bytes==allocation);
    g_ld_frames=121;a->busy=p;a->busy_frame=110;
    assert(!tp_grow_copy(b,n,n) && tp_reserved==n);
    g_ld_frames=140;
    assert(!tp_grow_copy(b,n+1,n) && tp_reserved==n);
    assert(tp_grow_copy(b,n,n) && b->bytes==allocation);
    assert(!a->bytes && !a->watched && !a->busy && !a->length);
    assert(!b->watched && !b->length && !b->hash && tp_reserved==n);
    p[n+5]++;
    view.offset=n;
    tp_texture_hash(1,&view,&readable,&upload);
    assert(upload==allocation && !memcmp(upload,p+n,n));
    // Revisit the old slot. It must read the source again.
    p[55]++;
    view.offset=0;
    tp_texture_hash(0,&view,&readable,&upload);
    assert(upload!=allocation && !memcmp(upload,p,n) && tp_reserved==2*n);
    g_ld_frames+=120;
    tp_texture_hash(0,&view,&readable,&upload);
    assert(!tp_grow_copy(a+2,2*n,2*n) && b->bytes==allocation);
    g_ld_frames+=120;
    assert(tp_grow_copy(a+2,2*n,2*n));
    assert(!a->bytes && !b->bytes && tp_reserved==2*n);
    assert(tp_recycles==1 && tp_reclaims==3);
    tp_release_textures();
    assert(!tp_reserved && !tp_reclaims && !tp_recycles);
    assert(VirtualFree(ordinary,0,MEM_RELEASE));
    assert(VirtualFree(arena,0,MEM_RELEASE));
    return 0;
}
"""
