"""Exercise the first-scene target reserve without a GPU or game data."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe"


@unittest.skipUnless(os.name == "nt" and CC.is_file(), "Requires the Windows kit toolchain")
class TitleTargets(unittest.TestCase):
    def test_ownership_matching_and_budget(self):
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp)/"targets.c"
            source.write_text(FIXTURE, encoding="ascii")
            exe = source.with_suffix(".exe")
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Werror", "-I", ROOT/"src",
                            source, "-ldxguid", "-o", exe], check=True)
            subprocess.run([exe], check=True, timeout=10)


FIXTURE = r"""
#include <windows.h>
#include <initguid.h>
#include <d3d12.h>
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include "frame_rate.h"
typedef uint64_t u64;
static unsigned g_ld_frames=25,tp_scale=4,tp_banks=2;
static unsigned spare,created,released,fail_after,queries;
static u64 cost=1ull<<20;
int tp_menu_spare(unsigned mib){return spare>=mib;}
#include "title_targets.inc"

static ID3D12Resource resources[512];
static unsigned char freed[512];
static ULONG STDMETHODCALLTYPE release(ID3D12Resource *r){
    assert(r>=resources && r<resources+created);
    assert(!freed[r-resources]++);
    ++released;
    return 0;
}
static ID3D12ResourceVtbl resources_vt={.Release=release};
static HRESULT STDMETHODCALLTYPE create(ID3D12Device *dev,const D3D12_HEAP_PROPERTIES *heap,
        D3D12_HEAP_FLAGS flags,const D3D12_RESOURCE_DESC *desc,D3D12_RESOURCE_STATES state,
        const D3D12_CLEAR_VALUE *clear,REFIID iid,void **out){
    if(fail_after && created==fail_after){fail_after=0;return E_OUTOFMEMORY;}
    assert(created<512);
    resources[created].lpVtbl=&resources_vt;
    *out=resources+created++;
    return S_OK;
}
static D3D12_RESOURCE_ALLOCATION_INFO *STDMETHODCALLTYPE info(ID3D12Device *dev,
        D3D12_RESOURCE_ALLOCATION_INFO *out,UINT mask,UINT n,const D3D12_RESOURCE_DESC *d){
    ++queries;
    assert(n==1 && d->Width && d->Height && d->SampleDesc.Count==1);
    out->SizeInBytes=cost;
    return out;
}
static ID3D12DeviceVtbl vt={.GetResourceAllocationInfo=info,.CreateCommittedResource=create};
static ID3D12Device dev={.lpVtbl=&vt};

static void take(tp_target_stock *s,int expected_hit){
    unsigned before=created,left=tp_title_left,retry=fail_after!=0;
    ID3D12Resource *r=NULL;
    HRESULT hr=tp_title_create(&dev,&s->heap,D3D12_HEAP_FLAG_NONE,&s->desc,s->state,
        s->clear.Format?&s->clear:NULL,&IID_ID3D12Resource,(void**)&r);
    assert(SUCCEEDED(hr) && r);
    assert(created==before+!expected_hit);
    assert(tp_title_left==(retry?0:left-expected_hit));
    release(r);
}

int main(void){
    _putenv("TP_NO_TITLE_TARGETS=");
    tp_title_prepare(&dev);
    assert(!created && !queries);
    spare=2048;
    tp_title_prepare(&dev);
    assert(!created && queries);
    spare=8192;
    cost=UINT64_MAX;
    tp_title_prepare(&dev);
    assert(!created);
    cost=1ull<<30;
    tp_title_prepare(&dev);
    assert(!created);
    cost=1ull<<20;
    fail_after=5;
    tp_title_prepare(&dev);
    assert(created==5 && released==5 && !tp_title_count && !tp_title_left);
    fail_after=0;
    tp_title_prepare(&dev);
    assert(tp_title_count && tp_title_count==tp_title_left);
    tp_target_stock mismatch=tp_title_stock[0];
    mismatch.clear.Color[1]=1;
    take(&mismatch,0);
    mismatch=tp_title_stock[0];mismatch.desc.SampleDesc.Count=4;
    take(&mismatch,0);
    mismatch=tp_title_stock[0];mismatch.heap.CreationNodeMask=1;
    take(&mismatch,0);
    mismatch=tp_title_stock[0];mismatch.state=D3D12_RESOURCE_STATE_COMMON;
    take(&mismatch,0);
    assert(!tp_title_begin);
    take(tp_title_stock,1);
    g_ld_frames+=7;
    tp_title_expire();
    assert(tp_title_left);
    ++g_ld_frames;
    tp_title_expire();
    assert(!tp_title_left && created==released);
    tp_title_prepare(&dev);
    for(unsigned i=0;i<TP_TITLE_TYPES;++i){
        tp_target_stock *s=tp_title_stock+i;
        assert(s->count==tp_title_plan[i].count*tp_banks);
        while(s->count)take(s,1);
        take(s,0);
    }
    tp_title_expire();
    assert(!tp_title_count && created==released);
    tp_title_prepare(&dev);
    fail_after=created;
    take(&mismatch,0);
    assert(!tp_title_count && created==released);
    tp_title_prepare(&dev);
    g_ld_frames=600;
    tp_title_expire();
    assert(!tp_title_count && created==released);
    tp_title_clear();
    assert(created==released);
}
"""

