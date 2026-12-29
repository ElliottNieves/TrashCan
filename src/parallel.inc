/* NPUA80247 US 01.00. Only the uniform grid jobs on the large job chain.
 * Preserve list order and the last job's mailbox / readable local store. */
extern __declspec(thread) int tp_private_job;
__declspec(thread) int tp_edge_simd;
extern spu_lifted_entry_fn tp_grid_lookup(const uint8_t*,uint32_t,int*);
extern u32 cellGcm_flip_request_count(void);
#include "worker_profile.inc"
#include "water_sample.h"
__declspec(thread) tp_water_sample *tp_water_current;
typedef struct {u32 bin,n,left,right,calls; LONGLONG front,workers,back;} tp_grid_cost;
// The main chain reports 12 binaries in both 28- and 50-job lists.
// Liquid chains use a separate thread and their own counters.
enum { TP_GRID_COST_SLOTS=24 };
static __declspec(thread) tp_grid_cost tp_costs[TP_GRID_COST_SLOTS];
static __declspec(thread) int tp_profile;
static LONGLONG tp_ticks(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
static void tp_measure_grid(u32 chain, LARGE_INTEGER start) {
    static __declspec(thread) u32 begin, count;
    static __declspec(thread) LONGLONG time;
    static __declspec(thread) u32 owner;
    LARGE_INTEGER now, hz;
    QueryPerformanceCounter(&now);
    u32 flip=cellGcm_flip_request_count();
    static __declspec(thread) int trace_stalls=-1;
    if(trace_stalls<0)trace_stalls=getenv("TP_STALLS")!=NULL;
    if(trace_stalls && tp_stamp())tp_record(start.QuadPart,14,chain,0,0);
    if(flip-tp_detail_first<30u && getenv("TP_TIMELINE"))
        fprintf(stderr,"[tp-span] %u %lu gridList %lld %lld\n",flip,GetCurrentThreadId(),start.QuadPart,now.QuadPart);
    if (owner!=chain) {owner=chain;begin=flip;count=0;time=0;}
    time+=now.QuadPart-start.QuadPart;
    count++;
    if(flip-begin>=120) {
        QueryPerformanceFrequency(&hz);
        fprintf(stderr,"[grid-time] chain=%x frames=%u..%u batches=%u ms_per_flip=%.2f\n",
               chain,begin,flip,count,1000.0*(double)time/hz.QuadPart/(flip-begin));
        if(tp_profile) for(int i=0;i<TP_GRID_COST_SLOTS;i++) {
            tp_grid_cost *c=&tp_costs[i];
            if(!c->calls)continue;
            double us=1e6/(hz.QuadPart*(double)(flip-begin));
            fprintf(stderr,"[grid-cost] %u %x n=%u left=%u right=%u lists=%u front=%.1f workers=%.1f back=%.1f us/flip\n",
                flip,c->bin,c->n,c->left,c->right,c->calls,c->front*us,c->workers*us,c->back*us);
            memset(c,0,sizeof(*c));
        }
        count=0;time=0;begin=flip;
    }
}
typedef struct {
    u32 base, count;
    spu_lifted_entry_fn fn;
    int image_id;
    tp_water_sample *samples;
    // Write sharing belongs on its own line, away from the job descriptor.
    __declspec(align(64)) volatile LONG next;
} tp_batch;
#include "grid_claim.h"

static void tp_worker_run(tp_batch* b) {
    int old=tp_private_job;
    tp_private_job=1;
    const LONG count=(LONG)b->count;
    const u32 base=b->base;
    const int image=b->image_id;
    const spu_lifted_entry_fn entry=b->fn;
    tp_water_sample *const samples=b->samples;
    for (;;) {
        LONG j=tp_grid_claim(&b->next,count);
        if (j>=count) break;
        if (samples) tp_water_current=samples+j;
        spu_run_spurs_job(entry,image,base+256*j,256);
        if (samples) tp_water_current=NULL;
    }
    tp_private_job=old;
}
static void CALLBACK tp_worker(PTP_CALLBACK_INSTANCE instance, void* arg, PTP_WORK work) {
    tp_worker_run((tp_batch*)arg);
}
#include "grid_team.h"
#include "water_list.h"
#include "water_fence.inc"
static int tp_grid(u32 chain, u32 base, u32 n, u32 stride) {
    if (chain<0x13000000 || chain>0x2f000000 || base<chain || stride!=256 || (n!=50 && n!=28 && n!=14)) return 0;
    static __declspec(thread) int lanes=-1, interval=0;
    static __declspec(thread) unsigned verified=0, batches=0;
    if (lanes<0) {
        const char *opt=getenv("TP_JOB_LANES");
        lanes=opt?atoi(opt):8;
        tp_profile=getenv("TP_GRID_PROFILE")!=NULL;
        if (lanes>12) lanes=12;
        lanes=tp_team_lanes(lanes);
        if (getenv("SPU_JOBPROF")) lanes=1;
        const char* interval_str=getenv("TP_COMPARE_LISTS");
        interval=interval_str?atoi(interval_str):0;
        fprintf(stderr,"[grid] lanes=%d compare_interval=%d\n",lanes,interval);
    }
    if (lanes<2) return 0;
    const u32 bin=vm_read32(base+4);
    const int liquid=bin==TP_LIQUID_EA;
    if(n==14 && !liquid)return 0;
    u32 hdr;
    if(liquid)hdr=TP_LIQUID_HEADER;
    else switch(bin) {
    case 0x663f00: hdr=0xe50010;break;
    case 0x65b780: case 0x663080: case 0x684e80: hdr=0xe500c0;break;
    case 0x65dd00: hdr=0xd50020;break;
    case 0x662200: case 0x683180: hdr=0xe50030;break;
    case 0x679a80: case 0x67d000: case 0x67de00: hdr=0xdd0020;break;
    case 0x67c200: hdr=0xdd0010;break;
    case 0x67ec00: hdr=0x26800b0;break;
    default:return 0;
    }
    const u32 width=liquid?TP_LIQUID_BYTES:bin==0x67c200?4096:8192;
    const u32 offset=0x30+(hdr&65535);
    u32 dest=vm_read32(base+offset+4), end=dest+n*width;
    if(liquid){
        static __declspec(thread) int enabled=-1;
        if(enabled<0) enabled=getenv("TP_SERIAL_LIQUID")==NULL;
        if(!enabled)return 0;
        int accepted=tp_liquid_independent(base,n,dest,chain);
        static __declspec(thread) unsigned seen;
        if(tp_profile && seen++<5){
            fprintf(stderr,"[tp-liquid] chain=%08x base=%08x n=%u accepted=%d",chain,base,n,accepted);
            for(u32 i=0;i<0x50;i+=4)fprintf(stderr," %08x",vm_read32(base+i));
            fprintf(stderr,"\n");
        }
        if(!accepted)return 0;
    }else if (dest<0x13000000 || dest>chain || end>chain || (dest&15)) return 0;
    // Optional address trace to identify grid inputs shared with main-memory render targets.
    static __declspec(thread) int trace_grid=-1;
    if(trace_grid<0)trace_grid=getenv("TP_TRACE_FLUID")!=NULL;
    if(trace_grid){
        u32 flip=cellGcm_flip_request_count();
        if(flip==1700 || flip==2640 || flip==5390){
            char line[900];
            int l=snprintf(line,sizeof(line),"[tp-fluid-grid] %u %06x n=%u dest=%08x..%08x src",flip,bin,n,dest,end);
            for(u32 k=0x30;k<offset;k+=8)
                l+=snprintf(line+l,sizeof(line)-l," %08x/%x",vm_read32(base+k+4),vm_read32(base+k));
            fprintf(stderr,"%s\n",line);
        }
    }
    // Neighbour reads at grid boundaries can touch the destination.
    // Serialize those edges, including everything up to the last such
    // read on the left and from the first such read on the right.
    u32 first=0, past=n-1;
    int independent_last=1;
    if(!liquid)for(u32 j=0;j<n;j++) {
        u32 d=base+256*j;
        if(vm_read64(d)!=bin || vm_read32(d+8)!=hdr || vm_read32(d+0x18)!=width ||
           vm_read32(d+0x24) || vm_read64(d+offset)!=dest+j*width) return 0;
        for(u32 k=0x30;k<offset;k+=8) {
            u32 size=vm_read32(d+k), ea=vm_read32(d+k+4);
            if(size>0x4000 || ea>0x2fff0000) return 0;
            if(ea<end && ea+size>dest) {
                if(j==n-1) independent_last=0;
                if(j<n/2) first=j+1;
                else if(j<past) past=j;
            }
        }
    }
    if(past<first+8) return 0;
    LARGE_INTEGER start;
    QueryPerformanceCounter(&start);
    tp_batch batch={base+256*first,past-first,NULL,0,NULL,0};
    batch.fn=tp_grid_lookup(vm_base+bin,(hdr>>16)*16,&batch.image_id);
    if (!batch.fn || (liquid && batch.image_id!=TP_LIQUID_IMAGE)) return 0;
    size_t bytes=n*width;
    static __declspec(thread) unsigned liquid_verified[2], liquid_calls;
    static __declspec(thread) int liquid_interval=-1;
    if(liquid && liquid_interval<0){
        const char* period=getenv("TP_CHECK_LIQUID");
        liquid_interval=period ? atoi(period) : 0;
    }
    int check=interval>0 && batches%(unsigned)interval==0;
    if(liquid && liquid_interval>0)check=liquid_calls++%(unsigned)liquid_interval==0;
    unsigned char* saved=check && !liquid?(unsigned char*)malloc(2*bytes):NULL;
    if (check && liquid) {
        batch.samples=(tp_water_sample*)calloc(n,sizeof(tp_water_sample));
        if(!batch.samples)return 0;
        for(u32 j=0;j<n;++j)batch.samples[j].ea=dest+j*width;
    }
    if(check && !saved && !batch.samples) return 0;
    int team=tp_team_use(lanes,liquid);
    PTP_WORK work=team?NULL:CreateThreadpoolWork(tp_worker,&batch,NULL);
    if (!team && !work) {free(saved);free(batch.samples);return 0;}
    if(saved) memcpy(saved,vm_base+dest,bytes);
    tp_edge_simd=1;
    for(u32 j=0;j<first;j++) jc_run_one_job(base+j*256,j,256);
    LONGLONG t1=tp_profile?tp_ticks():0;
    if(team)tp_team_submit(&tp_main_team,&batch);
    else for(int k=1;k<lanes;k++) SubmitThreadpoolWork(work);
    tp_worker_run(&batch);
    // The calling thread owns the visible final mailbox and LS snapshot.
    // A trailing job that reads any destination must wait for the barrier.
    int early_last=independent_last && past==n-1;
    if(early_last) {
        if(batch.samples)tp_water_current=batch.samples+past;
        jc_run_one_job(base+past*256,past,256);
        if(batch.samples)tp_water_current=NULL;
    }
    // The caller has already exhausted the shared work index. Cancel
    // unstarted callbacks and wait for all claimed jobs to finish.
    if(team)tp_team_finish(&tp_main_team);
    else{
        WaitForThreadpoolWorkCallbacks(work,TRUE);
        CloseThreadpoolWork(work);
    }
    LONGLONG t2=tp_profile?tp_ticks():0;
    if(!early_last) for(u32 j=past;j<n;j++) jc_run_one_job(base+j*256,j,256);
    tp_edge_simd=0;
    if(batch.samples) {
        int good=1;
        for(u32 j=0;j<n;j++){
            tp_water_sample *sample=batch.samples+j;
            if(sample->header_changed){
                fprintf(stderr,"[tp-liquid-race] flip=%u ea=%08x j=%u\n",cellGcm_flip_request_count(),sample->ea,j);
                good=0;
            }
            if(!tp_water_valid(sample)){good=0;break;}
            sample->inputs=sample->puts=0;
            sample->replay=1;
            tp_water_current=sample;
            jc_run_one_job(base+j*256,j,256);
            tp_water_current=NULL;
            if(!tp_water_valid(sample) || memcmp(sample->output,sample->serial,width)){
                good=0;
                fprintf(stderr,"[liquid-diff] flip=%u ea=%08x j=%u inputs=%d puts=%d invalid=%d\n",
                  cellGcm_flip_request_count(),sample->ea,j,sample->inputs,sample->puts,sample->invalid);
                break;
            }
        }
        if(!good){
            fprintf(stderr,"[grid] mismatch at list %u bin=%08x dest=%08x\n",batches,bin,dest);
            lanes=1;
        }else{
            ++verified;
            unsigned count=++liquid_verified[n==50];
            if(!(count&(count-1)) || !(count%100))
                fprintf(stderr,"[tp-liquid-ok] size=%u checked=%u\n",n,count);
        }
        free(batch.samples);
    }else if(saved) {
        memcpy(saved+bytes,vm_base+dest,bytes);
        memcpy(vm_base+dest,saved,bytes);
        for(u32 j=0;j<n;j++) jc_run_one_job(base+j*256,j,256);
        if(memcmp(vm_base+dest,saved+bytes,bytes)) {
            fprintf(stderr,"[grid] mismatch at list %u bin=%08x dest=%08x\n",batches,bin,dest);
            lanes=1;
        }else ++verified;
        free(saved);
    }
    if(tp_profile) for(int i=0;i<TP_GRID_COST_SLOTS;i++) {
        tp_grid_cost *c=&tp_costs[i];
        if(c->calls && (c->bin!=bin || c->n!=n))continue;
        c->bin=bin;c->n=n;c->left=first;c->right=n-past;c->calls++;
        c->front+=t1-start.QuadPart;c->workers+=t2-t1;c->back+=tp_ticks()-t2;
        break;
    }
    tp_measure_grid(chain,start);
    if(++batches<=4 || batches%1024==0)
        fprintf(stderr,"[grid] batches=%u verified=%u chain=%08x\n",batches,verified,chain);
    return 1;
}

