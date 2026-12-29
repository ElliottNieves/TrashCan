#pragma once
/* A thread must have staged at least 32,768 checked graphics jobs. Leave
 * unrelated tasks, audio, display, other processes and user affinity alone.
 * Only a single-group hybrid topology with at least six full P cores is
 * eligible. Mode 1 permits any P core. Mode 2 assigns a whole core per
 * busy thread, including its SMT sibling. */
typedef struct {
    DWORD_PTR mask;
    BYTE rank;
} tp_stage_core;
static DWORD_PTR tp_stage_mask(const tp_stage_core *cores,unsigned n,DWORD_PTR allowed,
                               unsigned index,int mode){
    if(!n || n>64 || index>=3 || (mode!=1 && mode!=2))return 0;
    BYTE top=0;
    DWORD_PTR all=0,fast=0,one=0;
    for(unsigned i=0;i<n;i++){
        if(!cores[i].mask || (all&cores[i].mask))return 0;
        all|=cores[i].mask;
        if(cores[i].rank>top)top=cores[i].rank;
    }
    if(all!=allowed)return 0;
    unsigned count=0;
    for(unsigned i=n;i>0;i--){
        const tp_stage_core c=cores[i-1];
        if(c.rank!=top)continue;
        fast|=c.mask;
        if(count++==index)one=c.mask;
    }
    if(count<6 || fast==all)return 0;
    return mode==1?fast:one;
}
static void tp_stage_placement(void){
    const char *s=getenv("TP_STAGE_PLACEMENT");
    if(!s || (*s!='1' && *s!='2') || s[1])return;
    int mode=s[0]-'0';
    DWORD_PTR process,system;
    GROUP_AFFINITY old;
    if(GetActiveProcessorGroupCount()!=1 ||
       !GetProcessAffinityMask(GetCurrentProcess(),&process,&system) || process!=system ||
       !GetThreadGroupAffinity(GetCurrentThread(),&old) || old.Group || old.Mask!=process)return;
    /* Up to 64 physical cores in a single group. */
    SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX info[64];
    DWORD bytes=sizeof(info);
    if(!GetLogicalProcessorInformationEx(RelationProcessorCore,info,&bytes))return;
    tp_stage_core cores[64];
    unsigned n=0;
    const size_t need=offsetof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX,Processor.GroupMask)+sizeof(GROUP_AFFINITY);
    for(unsigned pos=0;pos<bytes;){
        if(bytes-pos<need || n>=64)return;
        const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *r=(const void*)((const unsigned char*)info+pos);
        if(r->Relationship!=RelationProcessorCore || r->Size<need || r->Size>bytes-pos ||
           r->Processor.GroupCount!=1 || r->Processor.GroupMask[0].Group!=0)return;
        cores[n++]=(tp_stage_core){r->Processor.GroupMask[0].Mask,r->Processor.EfficiencyClass};
        pos+=r->Size;
    }
    static LONG slots;
    unsigned slot=(unsigned)InterlockedIncrement(&slots)-1;
    DWORD_PTR mask=tp_stage_mask(cores,n,process,slot,mode);
    if(mask && SetThreadAffinityMask(GetCurrentThread(),mask))
        fprintf(stderr,"[tp-placement] tid=%lu mode=%d mask=%llx\n",
                GetCurrentThreadId(),mode,(unsigned long long)mask);
}
