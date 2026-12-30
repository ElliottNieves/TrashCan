"""Compile two synthetic shaders and verify cold and cached pixel paths."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
CC=ROOT/".tools/mingw/bin/clang.exe"


@unittest.skipUnless(os.name=="nt" and CC.is_file(),"Requires Windows kit tools")
class ShaderPair(unittest.TestCase):
    def test_exact_code_cache_ownership_and_error_fallback(self):
        with tempfile.TemporaryDirectory() as temp:
            src=Path(temp)/"pair.c"
            src.write_text(FIXTURE,encoding="ascii")
            exe=src.with_suffix(".exe")
            subprocess.run([CC,"-std=c11","-O2","-I",ROOT/"src",src,"-o",exe,"-ld3dcompiler"],check=True)
            subprocess.run([exe],check=True,timeout=15)


FIXTURE=r"""
#include <windows.h>
#include <d3dcompiler.h>
#include <assert.h>
#include <stdio.h>
typedef unsigned u32;
typedef unsigned long long u64;
static DWORD owner;
static unsigned reads, writes, inserts;
static struct {ID3DBlob *ps_blobs;} g;
static ID3DBlob *on_disk;
static ID3DBlob *retain(ID3DBlob *code){
    assert(GetCurrentThreadId()==owner);
    if(code)code->lpVtbl->AddRef(code);
    return code;
}
static ID3DBlob *shader_blob_cache_find(ID3DBlob **slot,const char *s,u32 n,u64 key,int *hit,int *seen){
    return retain(*slot);
}
static ID3DBlob *shader_disk_cache_load(u32 stage,const char *s,u32 n,u64 key){
    ++reads;
    return retain(on_disk);
}
static void shader_disk_cache_store(u32 stage,const char *s,u32 n,u64 key,ID3DBlob *code){
    assert(stage=='P' && !on_disk);
    ++writes;
    on_disk=retain(code);
}
static void shader_blob_cache_insert_accounted(ID3DBlob **slot,const char *s,u32 n,
        u64 key,ID3DBlob *code,u32 stage,int seen){
    assert(!*slot && stage=='P');
    ++inserts;
    *slot=retain(code);
}
static void tp_shader_cost(const char *name,LARGE_INTEGER a,LARGE_INTEGER b,HRESULT hr){
    assert(GetCurrentThreadId()==owner && b.QuadPart>=a.QuadPart);
}
#include "shader_pair.inc"
static void compare(ID3DBlob *actual,const char *source,const char *name,const char *model){
    ID3DBlob *serial=NULL;
    assert(SUCCEEDED(D3DCompile(source,strlen(source),name,NULL,NULL,"main",model,0,0,&serial,NULL)));
    const size_t bytes=serial->lpVtbl->GetBufferSize(serial);
    assert(bytes==actual->lpVtbl->GetBufferSize(actual));
    assert(!memcmp(serial->lpVtbl->GetBufferPointer(serial),actual->lpVtbl->GetBufferPointer(actual),bytes));
    serial->lpVtbl->Release(serial);
    actual->lpVtbl->Release(actual);
}
int main(void){
    owner=GetCurrentThreadId();
    const char *vs="float4 main(float4 p:POSITION):SV_Position{return p;}";
    const char *ps="float4 main(float4 p:SV_Position):SV_Target{return p*0.25;}";
    ID3DBlob *v=NULL,*p=NULL;
    _putenv("TP_LEGACY_SHADER_PAIR=1");
    assert(!tp_shader_pair(vs,strlen(vs),ps,strlen(ps),1,&v,&p) && !reads);
    _putenv("TP_LEGACY_SHADER_PAIR=0");
    _putenv("TP_SHADER_TIMING=1");
    assert(!tp_shader_pair("bad",3,ps,strlen(ps),1,&v,&p));
    assert(!tp_shader_pair(vs,strlen(vs),"bad",3,2,&v,&p));
    assert(!v && !p && !writes && !inserts);
    reads=0;
    for(int trial=0;trial<3;trial++){
        if(trial==2){
            g.ps_blobs->lpVtbl->Release(g.ps_blobs);
            g.ps_blobs=NULL;
        }
        assert(tp_shader_pair(vs,strlen(vs),ps,strlen(ps),1,&v,&p));
        compare(v,vs,"xvs","vs_5_0");
        compare(p,ps,"xps","ps_5_0");
    }
    assert(reads==2 && writes==1 && inserts==2);
    g.ps_blobs->lpVtbl->Release(g.ps_blobs);
    assert(on_disk->lpVtbl->Release(on_disk)==0);
    return 0;
}
"""
