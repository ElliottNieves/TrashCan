"""Compare the startup compiler with a serial run, without requiring game data."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = ROOT/".tools/mingw/bin/clang.exe"

HARNESS = r"""
#include <windows.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <assert.h>
typedef uint64_t u64;
typedef uint32_t u32;
#include "shader_registers.inc"
typedef int shader_blob_cache_t;
static struct { shader_blob_cache_t vs_blobs, ps_blobs; } g;
static DWORD owner;
static unsigned hits, writes, inserted;
static int mixed;
static u64 fnv1a(const char *p, u32 n, u64 value){
    for (u32 i=0;i<n;i++) value=(value^(unsigned char)p[i])*1099511628211ull;
    return value;
}
static void tp_shader_cost(const char *s, LARGE_INTEGER a, LARGE_INTEGER b, HRESULT hr){
    assert(GetCurrentThreadId()==owner && b.QuadPart>=a.QuadPart);
}
static ID3DBlob *shader_disk_cache_load(u32 stage, const char *src, u32 n, u64 hash){
    assert(GetCurrentThreadId()==owner);
    if (!mixed || !strstr(src,"// cached")) return NULL;
    ID3DBlob *blob=NULL;
    assert(SUCCEEDED(D3DCreateBlob(n,&blob)));
    memcpy(blob->lpVtbl->GetBufferPointer(blob),src,n);
    hits++;
    return blob;
}
static void shader_disk_cache_store(u32 stage, const char *src, u32 n, u64 hash, ID3DBlob *b){
    assert(GetCurrentThreadId()==owner && b);
    writes++;
}
#define SHADER_BLOB_INSERTED 1
static int shader_blob_cache_insert(shader_blob_cache_t *cache, const char *src, u32 n, u64 hash, ID3DBlob *blob){
    assert(GetCurrentThreadId()==owner && blob);
    assert(fnv1a(src,n,1469598103934665603ull)==hash);
    unsigned len=(unsigned)blob->lpVtbl->GetBufferSize(blob);
    unsigned char *bytes=blob->lpVtbl->GetBufferPointer(blob);
    printf("%c %016llX %u ",cache==&g.vs_blobs?'V':'P',hash,len);
    for(unsigned i=0;i<len;i++) printf("%02x",bytes[i]);
    puts("");
    inserted++;
    return SHADER_BLOB_INSERTED;
}
#include "shader_prep.inc"
int main(int argc,char **argv){
    owner=GetCurrentThreadId();
    mixed=argc>1;
    tp_prepare_shaders();
    assert(inserted==hits+writes);
    return 0;
}
"""


def add(bank, stage, src):
    key = 1469598103934665603
    for b in src:
        key = ((key ^ b) * 1099511628211) & 0xffffffffffffffff
    (bank/f"{stage}_{key:016X}_{len(src):08X}.hlsl").write_bytes(src)


@unittest.skipUnless(CC.is_file(), "Requires the kit compiler")
class StartupShaders(unittest.TestCase):
    def test_publish_in_order_with_partial_cache_and_failures(self):
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            src, exe = folder/"test.c", folder/"test.exe"
            src.write_text(HARNESS, encoding="utf-8")
            subprocess.run([CC, "-O2", "-I", ROOT/"src", src, "-ld3dcompiler", "-o", exe],
                           check=True)
            for i in range(13):
                stage, semantic = ("V", "SV_Position") if i % 2 else ("P", "SV_Target")
                marker = "// cached" if i % 3 == 0 else ""
                add(folder, stage, (f"float4 main():{semantic} {{return {i}.0;}} {marker}").encode())
            add(folder, "V", b"invalid program")
            add(folder, "P", b"embedded\0byte")
            (folder/"P_bad.hlsl").write_text("bad", encoding="utf-8")
            env = dict(os.environ, TP_SHADER_BANK=tmp, TP_SHADER_TIMING="1")
            for mixed in (False, True):
                args = [exe, "mixed"] if mixed else [exe]
                env["TP_PREP_SERIAL"] = "1"
                before = subprocess.run(args, env=env, capture_output=True, check=True)
                del env["TP_PREP_SERIAL"]
                after = subprocess.run(args, env=env, capture_output=True, check=True)
                self.assertEqual(before.stdout, after.stdout)
                self.assertEqual(len(after.stdout.splitlines()), 13)
                self.assertIn(b"ready=13 failed=3", after.stderr)
                self.assertIn(b"loaded=5 compiled=8" if mixed else b"loaded=0 compiled=13",
                              after.stderr)
