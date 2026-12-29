"""Test a fixed trampoline edge on the penalty object's PPU lookup path.

All game source stays in the local build directory. Use the original call
body, including the stack store and both memory snapshots. Never substitute
a C library result for the guest flags or cache strings across game writes.
"""
from pathlib import Path
import hashlib

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / '.local/NPUA80247/generated'
OUT = ROOT / '.local/hk-name'
def unit(n):
    return (SRC / f'ppu_recomp_{n:03}.cpp').read_text()

def function(source, name):
    start = source.index('void func_' + name + '(ppu_context* ctx) {')
    return source[start:source.index('\n}', start)+2]

def bridge():
    body = function(unit(13),'00198410')
    end='        @@LOCAL(012,25455,60,0571b0bc6918f504)@@'
    prefix=body[:body.index(end)]
    if prefix.count('\n')!=5 or prefix.count('vm_write64(')!=1:
        raise ValueError('Recheck PPU import')
    direct = prefix.replace('void func_00198410','static inline void tp_call_1836a0')
    return prefix+end+'\n}', direct+'''        g_trampoline_fn = nullptr;
        func_001836A0(ctx);
}'''

def merged():
    wrapper, direct = bridge()
    compare = function(unit(12),'001836A0')
    if (hashlib.sha256(wrapper.encode()).hexdigest()!='f8776b2bc2c0e5f73e11950dfc552d82f62b794812023520992bda49ba52c7f2'
        or hashlib.sha256(compare.encode()).hexdigest()!='e0c1f8e3948dfa2a011baf68794310112eff2f877b9803f3f9d87834c81f4f55'):
        raise ValueError('Check the lookup wrapper and target before substituting')
    # Preserve the second memory snapshot, after the stack write. Retain
    # the trampoline drain in the caller even on the abnormal exit path.
    block=direct.replace('static inline void tp_call_1836a0','static __declspec(noinline) void tp_combined_1836a0')
    return block.replace('func_001836A0(ctx);',compare[compare.index('{'):])

def fixture():
    OUT.mkdir(parents=True,exist_ok=True)
    base=unit(7)
    head=base[:base.index('static inline uint32_t ppc_rlwinm(')]
    wrapper,fast=bridge()
    target=function(unit(12),'001836A0')
    (OUT/'control.cpp').write_text(head+wrapper+'\n'+target+'\n')
    (OUT/'trial.cpp').write_text(head+fast+'\n'+merged()+'\n#include "hk_name_test.inc"\n')
    print('Calls',function(base,'000F8BB8').count('func_00198410(ctx); DRAIN_TRAMPOLINE(ctx);'))
    print('Bridge',hashlib.sha256(wrapper.encode()).hexdigest())
def release():
    original=unit(7)
    target=function(original,'000F8BB8')
    if hashlib.sha256(target.encode()).hexdigest()!='ed19bd2be427e1c6d1db2b501449eb2fc76390f0d975555403d09105d9a2c63a':
        raise ValueError('Review the name lookup function')
    merged()  # Check both function digests. Keep the smaller direct variant.
    match='func_00198410(ctx); DRAIN_TRAMPOLINE(ctx);'
    replacement='tp_call_1836a0(ctx); DRAIN_TRAMPOLINE(ctx);'
    if target.count(match)!=71 or original.count(target)!=1:
        raise ValueError('Unexpected name lookup sites')
    return original.replace(target,bridge()[1]+'\n'+target.replace(match,replacement))

if __name__=='__main__':
    import sys
    if len(sys.argv)==1:
        fixture()
    elif len(sys.argv)==3 and sys.argv[1]=='--release':
        path=Path(sys.argv[2])
        if path.name!='tp_lookup.cpp':
            raise ValueError('Write only a local copy of the lifted unit')
        result=release()
        if not path.exists() or path.read_text()!=result:
            path.write_text(result,newline='\n')
    else:
        raise ValueError('Expected no arguments or --release path')
