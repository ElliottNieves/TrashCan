"""Optional per-channel scope labels for the isolated TPHavokProbe sampler.

Diagnostic only. The owner updates its own TLS tag with a relaxed store.
The sampler reads it only while the registered thread is suspended. No
stack inspection, host or guest addresses, or DLL names in the output.
"""
from pathlib import Path
from havok_store import replace


LABELS = {
    0: "unregistered", 1: "task-setup-cleanup", 2: "lifted-task", 3: "MFC-lookup",
    4: "MFC-release", 5: "GETLLAR", 6: "PUTLLC", 7: "PUTLLUC", 8: "halt",
    9: "taskset", 10: "overlay-DMA",
}


def label(n):
    if n in LABELS:
        return LABELS[n]
    for prefix, base in (("wrch", 1000), ("rdch", 2000), ("rchcnt", 3000), ("channel-wait", 4000)):
        if base <= n < base + 1000:
            return f"{prefix}-{n-base}"
    return f"unknown-{n}"


SCOPES = """
__declspec(thread) unsigned tp_hk_phase;
static inline unsigned tp_hk_mark(unsigned value) {
    unsigned prev=__atomic_load_n(&tp_hk_phase,__ATOMIC_RELAXED);
    if(prev)__atomic_store_n(&tp_hk_phase,value,__ATOMIC_RELAXED);
    return prev;
}
static inline void tp_hk_reset(unsigned *prev) {
    if(*prev)__atomic_store_n(&tp_hk_phase,*prev,__ATOMIC_RELAXED);
}
#define TP_HK_SCOPE(value) unsigned tp_saved __attribute__((cleanup(tp_hk_reset)))=tp_hk_mark(value)
"""


def channels(source, build):
    # The source copy lives in tp_havok, not in the top-level binary dir.
    dma = (build / "tp_dma.h").resolve().as_posix()
    source = replace(source, '#include "tp_dma.h"', f'#include "{dma}"')
    source = replace(source, "void spu_halt(spu_context* ctx)\n{",
                     SCOPES + "\nvoid spu_halt(spu_context* ctx)\n{\n    TP_HK_SCOPE(8);")
    # For parameter-only channel writes, skip the extra phase assignment.
    # The full MFC lookup and command execution remain separate. Returning
    # from the halt pad restores the outer setup tag even after a longjmp.
    for target, number in (
        ("int spu_run_with_halt(void (*entry)(spu_context*), spu_context* ctx)\n{", 2),
        ("static mfc_engine* mfc_for(spu_context* ctx)\n{", 3),
        ("void spu_mfc_release(spu_context* ctx)\n{", 4),
        ("cmd != MFC_PUTLLUC_CMD && cmd != MFC_PUTQLLUC_CMD)\n        return 0;",
         "cmd==MFC_GETLLAR_CMD?5u:cmd==MFC_PUTLLC_CMD?6u:7u"),
        ("case MFC_WrTagMask: ctx->mfc_tag_mask = v;    return;\n    default: break;\n    }", "1000u+channel"),
        ("u128 spu_rdch(spu_context* ctx, uint32_t channel)\n{", "2000u+channel"),
        ("uint32_t spu_rchcnt(spu_context* ctx, uint32_t channel)\n{", "3000u+channel"),
        ("if (!yz_ch_block() || spu_ch_ready(ctx, channel)) return;", "4000u+channel"),
        ("void spu_spurs_taskset_syscall(spu_context* ctx)   /* non-static: also called by the pure interpreter (spu_interp.c) */\n{", 9),
        ("void spu_overlay_note_get(spu_context* ctx, uint32_t ea, const uint8_t* ls, uint32_t size)\n{", 10),
    ):
        source = replace(source, target, target + f"\n    TP_HK_SCOPE({number});")
    return source


def sampler():
    source = Path(__file__).with_name("havok_profile.inc").read_text(encoding="utf-8")
    for before, after in (
        ("typedef struct tp_hk_slot {", "extern __declspec(thread) unsigned tp_hk_phase;\ntypedef struct tp_hk_slot {\n    unsigned *phase;"),
        ("slot->tid=GetCurrentThreadId();", "slot->phase=&tp_hk_phase;\n    __atomic_store_n(slot->phase,1,__ATOMIC_RELAXED);\n    slot->tid=GetCurrentThreadId();"),
        ("if(*link)*link=slot->next;", "if(*link)*link=slot->next;\n    __atomic_store_n(slot->phase,0,__ATOMIC_RELAXED);"),
        ("BOOL ok=FALSE;", "BOOL ok=FALSE;\n        unsigned phase=0;"),
        ("ok=GetThreadContext(h,&c);", "ok=GetThreadContext(h,&c);\n            phase=__atomic_load_n(slot.phase,__ATOMIC_RELAXED);"),
        (r"\tprobe_ticks\n", r"\tprobe_ticks\tphase\n"),
        (r"\t%llx\t%lld\n", r"\t%llx\t%lld\t%u\n"),
        ("rva,t.QuadPart-q.QuadPart);", "rva,t.QuadPart-q.QuadPart,phase);"),
    ):
        source = replace(source, before, after)
    return source


def variant(out, rule, files, source):
    if rule.count("tp_channels.c.obj") != 3 or rule.count(r"\tp_channels.c ||") != 1:
        raise ValueError("Unexpected channel target")
    rule = rule.replace("tp_channels.c.obj", "havok_channels.c.obj")
    rule = rule.replace(r"\tp_channels.c ||", r"\tp_havok\havok_channels.c ||")
    files[out / "tp_havok/havok_channels.c"] = channels((out / "tp_channels.c").read_text(encoding="utf-8"), out)
    files[out / "tp_havok/havok_phases.inc"] = sampler()
    include = Path(__file__).resolve().with_name("havok_profile.inc").as_posix()
    return rule, replace(source, include, "havok_phases.inc")
