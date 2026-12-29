"""Build an isolated Stage 4 Havok DMA ownership comparison.

Run python -B probe/havok_local_mfc.py after refreshing TPEffectsProbe.
The existing diagnostic TPHavokProbe executable is the only executable target.
TP_HAVOK_LOCAL_MFC=1 enables both tasks, collide or integrate isolates one,
and absent/0 is the regular path. Requires an offline benchmark replay.
No changes to execution order, stack cleanup, local-store initialization,
channel operations, reservation handling or the worker pool.
"""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path
import re
import subprocess

from havok_store import replace

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
OUT = ROOT/'build-probe'
CHECK_DIR = ROOT/'.local'/'havok-local-mfc'

def scoped_abi():
    header=(ROOT/'ps3recomp/runtime/spu/spu_lifted_job.h').read_text(encoding='utf-8')
    start=header.index('static inline int32_t spu_run_lifted_job_abi(')
    end=header.index('static inline int32_t spu_run_lifted_job_img(',start)
    abi=header[start:end]
    if sha256(abi.encode()).hexdigest()!='3c8b4aa0d68bebf02ee2519a3f03e45a37546068565509b4459de116e288ba75':
        raise ValueError('Review changed SPU job ownership and callbacks')
    # Raw workers can be published to another thread. The two Havok jobs are
    # run-to-completion on their owning thread with opts==NULL. The halt
    # status is used only by the raw-worker trace inside that same opts guard.
    abi=replace(abi,'spu_run_lifted_job_abi(', 'tp_local_task_abi(')
    abi=replace(abi,'    if (!entry) return -1;', '''    if (opts || !spurs_task_abi || args_ea || !entry ||
        (image_id!=281619384 && image_id!=298404646))
        return spu_run_lifted_job_abi(entry,local_store,args_ea,image_id,spurs_task_abi,r3_override,opts);
    tp_local_mfc_report(image_id);''')
    abi=replace(abi,'_halted = spu_run_with_halt(entry, &ctx);', 'tp_run_grid_job(entry, &ctx);')
    if abi.count('spu_mfc_release(&ctx);')!=2 or abi.count('spu_coh_unregister(&ctx);')!=1:
        raise ValueError('Expected all normal engine and reservation cleanup')
    return 'extern void tp_run_grid_job(void (*)(spu_context*),spu_context*);\n'+abi

def registry_check():
    # This is the exact nest-safe engine and cleanup scope exercised by
    # test_mfc_lifetime.py. Stop if its implementation or lifetime changes.
    source=(OUT/'tp_channels.c').read_text(encoding='utf-8')
    start=source.index('typedef struct spu_mfc_slot')
    end=source.index('/* ===',source.index('void spu_mfc_forget_range',start))
    if sha256(source[start:end].encode()).hexdigest()!='ae9d48eae0131edfb2bb6ce1b571157323e2728bc3344cd977f322baf9ac62a5':
        raise ValueError('Review changed MFC registry and private engine scope')

def variant():
    registry_check()
    source=(OUT/'tp_workload.c').read_text(encoding='utf-8')
    start=source.index('static void spu_async_run(')
    end=source.index('static DWORD WINAPI spu_async_thread(',start)
    if sha256(source[start:end].encode()).hexdigest()!='2faf424fcd54c0e55344738b9605ea64c14ffda757a5cb9279a0a8ccecd09581':
        raise ValueError('Review changed asynchronous task lifetime')
    hook=f'#include "{(HERE/"havok_local_mfc.h").as_posix()}"\n'
    source=source[:start]+hook+scoped_abi()+'\n'+source[start:]
    source=replace(source,'    int64_t tp_submitted;','    int tp_local_mfc;\n    int64_t tp_submitted;')
    marker='    j->fn = fn; j->image_id = image_id;'
    source=replace(source,marker,marker+'''
    {
        extern uint8_t *vm_base;
        j->tp_local_mfc=vm_base && tp_local_mfc_eligible(tp_local_mfc_requested(),
            image_id,(uintptr_t)image-(uintptr_t)vm_base,image_size,fp,args_ea);
    }''')
    target='            int32_t rc = spu_run_lifted_job_abi(j->fn, ls,'
    return replace(source,target,'''            int32_t rc = j->tp_local_mfc && !ts_slot
                ? tp_local_task_abi(j->fn,ls,j->args_ea,j->image_id,1,j->have_r3 ? j->r3 : 0,0)
                : spu_run_lifted_job_abi(j->fn, ls,''')

def prepare():
    rule=(OUT/'chain_stage.ninja').read_text(encoding='utf-8')
    if ('motion_pacer.cpp.obj' in rule or rule.count('build TPEffectsProbe.exe:')!=1 or
            rule.count('tp_effects.map')!=1 or rule.count('tp_workload.c.obj')!=3 or
            rule.count(r'\tp_workload.c ||')!=1 or rule.count('ps3recomp_runtime.lib')<3):
        raise ValueError('Refresh the regular stage build and review runtime target names')
    rule=rule.replace('TPEffectsProbe.', 'TPHavokProbe.').replace('tp_effects.map','tp_havok.map')
    rule=rule.replace('tp_workload.c.obj','local_mfc_workload.c.obj')
    rule=rule.replace(r'\tp_workload.c ||',r'\tp_havok\local_mfc_workload.c ||')
    rule=rule.replace('ps3recomp_runtime.lib','tp_local_mfc_runtime.lib')
    return {'tp_havok/local_mfc_workload.c':variant(), 'local_mfc.ninja':rule}

def fixture(files):
    import test_mfc_lifetime
    test_mfc_lifetime.OUT=CHECK_DIR
    test_mfc_lifetime.prepare()
    # Inspect the same source used for the diagnostic with compile-only /Zs.
    (CHECK_DIR/'local_mfc_workload.c').write_text(files['tp_havok/local_mfc_workload.c'],encoding='utf-8')
    src=(CHECK_DIR/'lifetime.c').read_text(encoding='utf-8')
    end='int main(void) {\n    int status = lookup_main();'
    intro='#include "havok_local_mfc.h"\n'+scoped_abi()+'\n#include "test_havok_local_mfc.inc"\n'
    # The upstream lookup test intentionally saturates its cache generation.
    # Exercise the private call before that saturation, then run all original
    # ownership tests on a clean registry.
    src=replace(src,end,intro+'int main(void) {\n    exercise_local_mfc();\n    int status = lookup_main();')
    (CHECK_DIR/'local.c').write_text(src,encoding='utf-8')

def main():
    ap=ArgumentParser(description=__doc__)
    exclusive=ap.add_mutually_exclusive_group()
    exclusive.add_argument('--check-only',action='store_true')
    exclusive.add_argument('--fixture',action='store_true')
    exclusive.add_argument('--dry-run',action='store_true')
    args=ap.parse_args()
    files=prepare()
    if args.check_only:
        print('Havok local engine anchors and stage layout checked')
        return
    if args.fixture:
        fixture(files)
        return
    for file,text in files.items():
        target=OUT/file
        target.parent.mkdir(exist_ok=True,parents=True)
        if not target.exists() or target.read_text(encoding='utf-8')!=text:
            target.write_text(text,encoding='utf-8',newline='\n')
    cmd=['ninja','-f','local_mfc.ninja','-j','2','TPHavokProbe.exe']
    plan=subprocess.check_output(cmd+['-n'],text=True,cwd=OUT)
    print(plan[:480])
    if 'no work to do' in plan:
        return
    steps=[s for s in plan.splitlines() if re.match(r'^\[\d+/\d+\]',s)]
    allowed=('local_mfc_workload.c.obj','tp_local_mfc_runtime.lib','TPHavokProbe.exe')
    if not steps or len(steps)>3 or not all(s.endswith(allowed) for s in steps):
        raise ValueError('Refresh the stage build. Unexpected work in the standalone plan.')
    if not args.dry_run:
        subprocess.run(cmd,cwd=OUT,check=True)

if __name__=='__main__':
    main()
