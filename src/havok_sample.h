#pragma once
/* Optional synthetic replay diagnostics only. Input snapshots, never local
 * stores, task arguments or edited results. Each translation unit is one
 * image, with its own lock, stream and hard cap. */
#include <windows.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
extern unsigned cellGcm_flip_request_count(void);
static __declspec(thread) unsigned tp_havok_countdown;
static __declspec(thread) unsigned tp_havok_rng;
static void tp_havok_sample_init(void) {
    const char *s=getenv("TP_HAVOK_SAMPLE"), *b=getenv("TP_GRID_BENCH"), *r=getenv("TP_REPLAY_PAD");
    if(s && !strcmp(s,"1") && b && !strcmp(b,"1") && r && !strcmp(r,"1") &&
       !getenv("TP_INTERACTIVE")) {
        tp_havok_rng=GetCurrentThreadId()|1u;
        tp_havok_countdown=256;
    }
}
static __declspec(noinline) void tp_havok_sample(const u128 *g,const char *name) {
    static SRWLOCK lock=SRWLOCK_INIT;
    static FILE *output;
    static unsigned count;
    enum { limit=8192 };
    /* Sample irregularly to avoid always hitting the same loop position. */
    tp_havok_rng=tp_havok_rng*1664525u+1013904223u;
    tp_havok_countdown=128+(tp_havok_rng>>24);
    unsigned flip=cellGcm_flip_request_count();
    if(flip<2100)return;
    AcquireSRWLockExclusive(&lock);
    if(!count){
        output=fopen("havok-" TP_HAVOK_IMAGE "-v1.bin","wbx");
        if(!output) {
            fprintf(stderr,"[tp-havok-rz] cannot create " TP_HAVOK_IMAGE " capture\n");
            count=limit;
        }
    }
    if(count<limit) {
        struct {
            char name[24];
            unsigned flip,thread;
            u128 input[128];
        } row;
        _Static_assert(sizeof(row)==2080,"Havok capture layout");
        memset(row.name,0,sizeof row.name);
        memcpy(row.name,name,strlen(name));
        row.flip=flip;
        row.thread=GetCurrentThreadId();
        memcpy(row.input,g,sizeof row.input);
        if(fwrite(&row,sizeof row,1,output)!=1){
            fprintf(stderr,"[tp-havok-rz] failed writing " TP_HAVOK_IMAGE " capture\n");
            count=limit;
        } else if(!(++count & 127))fflush(output);
        if(count>=limit) {
            fclose(output);
            output=NULL;
        }
    }
    if(count>=limit)tp_havok_countdown=0;
    ReleaseSRWLockExclusive(&lock);
}
