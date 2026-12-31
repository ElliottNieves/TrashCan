"""Compare synthetic shaders, including register initialisation and cache paths."""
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
#include "shader_registers.inc"
#define D3DCompile(...) tp_compile_raw(__VA_ARGS__)
#include "shader_pair.inc"
#undef D3DCompile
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
    const char *vs="float4 main(float4 p:POSITION):SV_Position{\n"
        "    float4 v[16];\n"
        "    [unroll] for (int _k=0;_k<16;_k++) v[_k]=float4(0,0,0,1);\n"
        "    v[15].xy=p.xy;\n"
        "    float4 r[32]; float4 o[16];\n"
        "    [unroll] for (int _i=0;_i<32;_i++) r[_i]=(float4)0;\n"
        "    [unroll] for (int _j=0;_j<16;_j++) o[_j]=float4(0,0,0,1);\n"
        "    r[31].z=p.z; return r[31]+o[15]+v[15];}";
    const char *ps="float4 main(float4 p:SV_Position):SV_Target{\n"
        "    float4 r[48]; float4 h[48];\n"
        "    [unroll] for (int _i = 0; _i < 48; _i++) { r[_i] = (float4)0; h[_i] = (float4)0; }\n"
        "    h[47].xy=p.xy; r[0].w=0.25; return h[47]+r[0];}";
    SIZE_T n;
    _putenv("TP_LEGACY_SHADER_INIT=1");
    assert(!tp_expand_registers(ps,strlen(ps),0,&n));
    _putenv("TP_LEGACY_SHADER_INIT=0");
    char *vs_fast=tp_expand_registers(vs,strlen(vs),1,&n);
    assert(vs_fast && n==strlen(vs_fast) && !strstr(vs_fast,"unroll"));
    assert(strstr(vs_fast,"v[15]=float4(0,0,0,1)") && !strstr(vs_fast,"v[14]"));
    free(vs_fast);
    char *ps_fast=tp_expand_registers(ps,strlen(ps),0,&n);
    assert(ps_fast && n==strlen(ps_fast) && !strstr(ps_fast,"unroll"));
    assert(strstr(ps_fast,"h[47]=(float4)0") && !strstr(ps_fast,"r[1]"));
    free(ps_fast);
    const char *unhandled[]={"r[p.x]", "h[48]", "h [0]", "r[01]", "f(r)", "r[0+1]", "r["};
    for(unsigned i=0;i<sizeof(unhandled)/sizeof(*unhandled);++i){
        char changed[512];
        int len=snprintf(changed,sizeof(changed),"%s%s",ps,unhandled[i]);
        assert(len>0 && len<sizeof(changed));
        assert(!tp_expand_registers(changed,len,0,&n));
    }
    assert(!tp_expand_registers("bad",3,0,&n));
    assert(!tp_expand_registers(ps,strlen(ps)+1,0,&n));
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
