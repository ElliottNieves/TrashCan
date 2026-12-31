"""Exercise texture placement and heap ownership without a D3D12 device."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe" if os.name == "nt" else shutil.which("cc")


@unittest.skipUnless(CC and Path(CC).is_file(), "Requires a C compiler")
class TexturePages(unittest.TestCase):
    def test_placement_retirement_and_fallback(self):
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp)/"pages.c"
            src.write_text(FIXTURE, encoding="ascii")
            exe = src.with_suffix(".exe")
            subprocess.run([CC, "-std=c11", "-Wall", "-Werror", "-O2", "-I", ROOT/"src",
                            src, "-o", exe], check=True)
            env = os.environ.copy()
            env.pop("TP_NO_TEXTURE_PAGES", None)
            subprocess.run([exe], check=True, timeout=5, env=env)


FIXTURE = r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint32_t u32;
typedef struct {u32 a,b,c; unsigned char d[8];} GUID;
static const GUID IID_ID3D12Heap={1}, IID_ID3D12Resource={2};
#define FAILED(hr) ((hr)<0)
enum { D3D12_HEAP_TYPE_DEFAULT=1, D3D12_HEAP_FLAG_ALLOW_ONLY_NON_RT_DS_TEXTURES=2,
       D3D12_RESOURCE_STATE_COPY_DEST=3, D3D12_RESOURCE_BARRIER_TYPE_ALIASING=4,
       D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT=65536 };
typedef struct {u32 SizeInBytes; struct {int Type;} Properties; int Flags;} D3D12_HEAP_DESC;
enum {DXGI_FORMAT_BC1_UNORM=71,DXGI_FORMAT_BC2_UNORM=74,DXGI_FORMAT_BC3_UNORM=77};
typedef struct {u32 Width,Height,Format;} D3D12_RESOURCE_DESC;
typedef struct {uint64_t SizeInBytes,Alignment;} D3D12_RESOURCE_ALLOCATION_INFO;
typedef struct object Obj,ID3D12Heap,ID3D12Resource,IUnknown;
typedef struct {int Type; struct {Obj *pResourceBefore,*pResourceAfter;} Aliasing;} D3D12_RESOURCE_BARRIER;
struct object {const struct methods *lpVtbl; int refs; Obj *owner; u32 end;};
static const struct methods {
    void (*Release)(Obj*);
    int (*CreateHeap)(Obj*,const D3D12_HEAP_DESC*,const GUID*,void**);
    void (*GetResourceAllocationInfo)(Obj*,D3D12_RESOURCE_ALLOCATION_INFO*,int,int,const D3D12_RESOURCE_DESC*);
    int (*CreatePlacedResource)(Obj*,Obj*,u32,const D3D12_RESOURCE_DESC*,int,void*,const GUID*,void**);
    int (*SetPrivateDataInterface)(Obj*,const GUID*,Obj*);
    void (*ResourceBarrier)(Obj*,int,D3D12_RESOURCE_BARRIER*);
} methods;
static Obj device={&methods},list={&methods};
static struct {Obj *dev,*list;} g={&device,&list};
static u32 g_ld_frames;
static int budget;
int tp_menu_upload_budget(void){return budget;}
#include "texture_pages.inc"

enum { SLOT=2u<<20, SLOTS=TP_TEX_PAGE_BYTES/SLOT, TOTAL=SLOTS*TP_TEX_PAGE_COUNT };
static Obj heaps[TP_TEX_PAGE_COUNT],textures[TOTAL];
static int pages,created,barriers,fail_heap,fail_place,no_interface;
static D3D12_RESOURCE_ALLOCATION_INFO info={SLOT,65536};
static void release(Obj *p){
    assert(p->refs>0);
    if(!--p->refs && p->owner)release(p->owner);
}
static int heap(Obj *d,const D3D12_HEAP_DESC *hd,const GUID *id,void **out){
    assert(d==&device && id==&IID_ID3D12Heap && hd->SizeInBytes==TP_TEX_PAGE_BYTES);
    assert(hd->Properties.Type==1 && hd->Flags==2 && pages<TP_TEX_PAGE_COUNT);
    if(fail_heap)return -1;
    heaps[pages]=(Obj){&methods,1};
    *out=&heaps[pages++];
    return 0;
}
static void allocation(Obj *d,D3D12_RESOURCE_ALLOCATION_INFO *out,int mask,int n,const D3D12_RESOURCE_DESC *rd){
    assert(d==&device && !mask && n==1 && rd);
    *out=info;
}
static int place(Obj *d,Obj *p,u32 off,const D3D12_RESOURCE_DESC *rd,int state,void *clear,const GUID *id,void **out){
    assert(d==&device && p==&heaps[pages-1] && p->refs>0 && rd && state==3 && !clear && id==&IID_ID3D12Resource);
    assert(off%65536==0 && off>=p->end && off+info.SizeInBytes<=TP_TEX_PAGE_BYTES);
    if(fail_place)return -1;
    p->end=off+info.SizeInBytes;
    assert(created<TOTAL);
    textures[created]=(Obj){&methods,1};
    *out=&textures[created++];
    return 0;
}
static int attach(Obj *t,const GUID *key,Obj *p){
    assert(key && !t->owner && p==&heaps[pages-1]);
    if(no_interface)return -1;
    t->owner=p;
    p->refs++;
    return 0;
}
static void barrier(Obj *l,int n,D3D12_RESOURCE_BARRIER *b){
    assert(l==&list && n==1 && b->Type==4 && !b->Aliasing.pResourceBefore);
    assert(barriers<created && b->Aliasing.pResourceAfter==&textures[barriers]);
    assert(textures[barriers].owner);
    ++barriers;
}
static const struct methods methods={release,heap,allocation,place,attach,barrier};

int main(void){
    D3D12_RESOURCE_DESC rd={512,512,0};
    assert(!tp_tex_place(&rd) && !pages && !tp_tex_pages.disabled);
    budget=1;
    assert(!tp_tex_place(&(D3D12_RESOURCE_DESC){513,1,0}));
    rd=(D3D12_RESOURCE_DESC){2048,2048,DXGI_FORMAT_BC1_UNORM};
    info.Alignment=4096;
    assert(!tp_tex_place(&rd));
    info.Alignment=65536;
    info.SizeInBytes=SLOT+1;
    assert(!tp_tex_place(&rd) && !pages);
    info.SizeInBytes=SLOT;
    for(int i=0;i<3;i++){
        fail_heap=i==0;fail_place=i==1;no_interface=i==2;
        assert(!tp_tex_place(&rd) && tp_tex_pages.disabled && !barriers);
        assert(pages==(i!=0) && created==(i==2) && !textures[0].refs);
        tp_tex_pages_close();
        assert(!heaps[0].refs);
        pages=created=0;
    }
    no_interface=0;
    for(int i=0;i<TOTAL;i++){
        /* Force alignment padding between slots and an exact fit at the end. */
        info.SizeInBytes=(i%SLOTS==SLOTS-1)?SLOT:SLOT-17;
        if(i==SLOTS){
            budget=0;
            assert(!tp_tex_place(&rd) && pages==1 && heaps[0].refs==SLOTS+1);
            budget=1;
        }
        assert(tp_tex_place(&rd)==&textures[i] && barriers==i+1);
        assert(pages==i/SLOTS+1);
    }
    assert(!tp_tex_place(&rd) && barriers==TOTAL);
    for(int i=0;i<TOTAL;i+=SLOTS){
        Obj *p=&heaps[i/SLOTS];
        if(i==TOTAL-SLOTS)tp_tex_pages_close();
        assert(p->refs==SLOTS);
        for(int j=0;j<SLOTS;j++){
            release(&textures[i+j]);
            assert(p->refs==SLOTS-j-1);
        }
    }
    return 0;
}
"""
