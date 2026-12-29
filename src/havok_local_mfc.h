#pragma once
/* Stage diagnostic only. Use the registry's existing image identity and
 * the dispatcher's fingerprint, not another potentially racing guest read.
 * IDs, byte lengths and addresses are specific to NPUA80247. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static int tp_local_mfc_requested(void) {
    static __declspec(thread) int choice=-1;
    if (choice<0) {
        const char *s=getenv("TP_HAVOK_LOCAL_MFC");
        choice=0;
        if (s && getenv("TP_GRID_BENCH") && getenv("TP_REPLAY_PAD") &&
            !getenv("TP_INTERACTIVE") && !getenv("SPU_PCSAMPLE") &&
            !getenv("SPU_LOCKSTEP") && !getenv("LBP_PERSIST_LS")) {
            if (!strcmp(s,"1")) choice=3;
            else if (!strcmp(s,"collide")) choice=1;
            else if (!strcmp(s,"integrate")) choice=2;
        }
    }
    return choice;
}

static int tp_local_mfc_eligible(int requested, int id, uintptr_t ea,
                                 uint32_t bytes, uint64_t fingerprint, uint32_t args) {
    if (!requested || args) return 0;
    if (id==281619384 && ea==0x685d00u && bytes==145620u &&
        fingerprint==UINT64_C(0xc0c35264244b9928)) return (requested&1)!=0;
    if (id==298404646 && ea==0x6a9600u && bytes==94108u &&
        fingerprint==UINT64_C(0xa6d1c34412a16aa3)) return (requested&2)!=0;
    return 0;
}

static void tp_local_mfc_report(int id) {
    static volatile LONG announced[2];
    static __declspec(thread) unsigned seen;
    const unsigned index=(id==298404646);
    if (seen&(1u<<index)) return;
    seen|=1u<<index;
    if (InterlockedCompareExchange(announced+index,1,0)==0)
        fprintf(stderr,"[tp-task-mfc] isolated private DMA engine image=%d\n",id);
}
