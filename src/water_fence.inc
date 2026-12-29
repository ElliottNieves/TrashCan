// JobWater + JobOil use a single producer and chain. Its four lists
// rewrite 128 in-place records. A slow host or a reference replay can
// cross the next label callback before the previous list's last PUT.
// The PPU callback ALSO polls event flags. Never wait for its own flag.
// The independent chain walker signals directly after the final oil job.
static SRWLOCK tp_water_lock=SRWLOCK_INIT;
static CONDITION_VARIABLE tp_water_done=CONDITION_VARIABLE_INIT;
static u32 tp_water_owner, tp_water_pending, tp_water_count, tp_water_stops;
static int tp_water_disabled;

#include "water_snapshot.h"
#include "oil_motion.h"
#include "water_particles.h"
static SRWLOCK tp_water_snapshot_lock=SRWLOCK_INIT;
static tp_water_snapshot tp_water_bank[TP_WATER_HISTORY];
static tp_water_snapshot tp_oil_bank[TP_WATER_HISTORY];
static tp_drop_frame tp_drop_bank[TP_DROP_HISTORY];
static unsigned tp_drop_request;
static int tp_drop_oil;
int tp_water_acquire_drops(unsigned request,tp_drop_frame *dst) {
    AcquireSRWLockShared(&tp_water_lock);
    const tp_drop_frame *s=&tp_drop_bank[(request-1)%TP_DROP_HISTORY];
    int ok=tp_drop_copy(dst,s,request);
    ReleaseSRWLockShared(&tp_water_lock);
    return ok;
}
int tp_water_acquire(unsigned request,tp_water_snapshot *copy,tp_water_snapshot *oil) {
    AcquireSRWLockShared(&tp_water_snapshot_lock);
    int ok=tp_water_pick(tp_water_bank,request,copy);
    if(oil){
        oil->valid=0;
        if(ok)tp_water_pick(tp_oil_bank,request,oil);
    }
    ReleaseSRWLockShared(&tp_water_snapshot_lock);
    /* The private copies can be checked after releasing the PPU. */
    if(oil && !tp_oil_coherent(copy,oil))oil->valid=0;
    return ok;
}

/* Observe the PPU's own completed player-zero rim writes (0x143770).
 * Sample before returning to the producer. Do not gate the RSX reader
 * on these diagnostics or mix in the independent SPU job input arrays. */
void tp_water_generated(u32 manager) {
    if(manager<0x10000000 || manager>=0x2fe00000)return;
    const char *opt=getenv("TP_WATER_SNAPSHOT");
    unsigned flip=cellGcm_flip_request_count();
    if(tp_water_use_snapshot(opt,getenv("TP_POSE60")!=NULL,getenv("TP_POSE_IDENTITY")!=NULL)){
        int oil=(tp_oil_surface_flags()&1) &&
            manager<=0x30000000u-TP_OIL_FACE_OFFSET-TP_WATER_FACE_BYTES;
        AcquireSRWLockExclusive(&tp_water_snapshot_lock);
        tp_water_publish(&tp_water_bank[flip%TP_WATER_HISTORY],flip,vm_base+manager);
        if(oil)tp_oil_publish(&tp_oil_bank[flip%TP_WATER_HISTORY],flip,vm_base+manager);
        ReleaseSRWLockExclusive(&tp_water_snapshot_lock);
    }
    opt=getenv("TP_WATER_TRACE");
    if(!opt || strcmp(opt,"2"))return;
    if(flip<1400 || flip>3240)return;
    u32 base=manager+0x176740; /* 59-wide padded grid, 51 active columns */
    u32 front=manager+0x1feaf0;
    u32 level=vm_read32(0x910c80);
    int have_level=level>=0x10000 && level<0x2fffff00;
    fprintf(stderr,"[tp-water-generated] flip=%u ticks=%lld manager=%08x levels=%08x,%08x "
                   "surface=%08x,%08x,%08x front=%08x,%08x,%08x oil=%08x\n",
            flip,tp_ticks(),manager,have_level?vm_read32(level+0xbc):0,have_level?vm_read32(level+0xcc):0,
            vm_read32(base+4),vm_read32(base+48*(8*59+25)+4),vm_read32(base+48*50+4),
            vm_read32(front+4),vm_read32(front+48*25+4),vm_read32(front+48*50+4),
            vm_read32(manager+0x201130+48*25+4));
}

void tp_water_wait(u32 manager) {
    AcquireSRWLockExclusive(&tp_water_lock);
    if(tp_water_pending && tp_water_owner==manager){
        LONGLONG start=tp_ticks();
        while(tp_water_pending && tp_water_owner==manager){
            if(!SleepConditionVariableSRW(&tp_water_done,&tp_water_lock,250,0)){
                fprintf(stderr,"[tp-liquid-fail] timeout manager=%08x sequence=%u\n",manager,tp_water_count);
                tp_water_disabled=1;
                tp_water_pending=0;
                break;
            }
        }
        unsigned k=++tp_water_stops;
        if(!(k&(k-1)) || !(k%100)){
            LARGE_INTEGER hz;
            QueryPerformanceFrequency(&hz);
            fprintf(stderr,"[tp-liquid-wait] count=%u us=%.1f sequence=%u\n",
                k,1e6*(tp_ticks()-start)/hz.QuadPart,tp_water_count);
        }
    }
    ReleaseSRWLockExclusive(&tp_water_lock);
}
void tp_water_submit(u32 manager) {
    const char *points=getenv("TP_WATER_POINTS"),*snap=getenv("TP_WATER_SNAPSHOT");
    const char *oil=getenv("TP_OIL_SNAPSHOT");
    unsigned request=(!points || !strcmp(points,"1")) && (!snap || !strcmp(snap,"1")) ?
                     cellGcm_flip_request_count():0;
    AcquireSRWLockExclusive(&tp_water_lock);
    if(!tp_water_disabled && manager>=0x10000000u && manager<0x2fe00000u){
        if(tp_water_owner!=manager){
            tp_water_owner=manager;
            tp_water_count=0;
        }
        tp_water_pending=1;
        tp_drop_request=request;
        tp_drop_oil=oil && !strcmp(oil,"1");
    }
    ReleaseSRWLockExclusive(&tp_water_lock);
}
static void tp_water_signal(u32 base,u32 count,u32 stride) {
    if(count!=14 || stride!=256 || vm_read32(base+4)!=TP_LIQUID_EA ||
       vm_read32(base+8)!=TP_LIQUID_HEADER)return;
    u32 addr=vm_read32(base+0x34);
    AcquireSRWLockExclusive(&tp_water_lock);
    if(tp_water_pending && addr==tp_water_owner+0xc0+114*TP_LIQUID_BYTES){
        if(tp_drop_request)
            tp_drop_publish(&tp_drop_bank[tp_drop_request%TP_DROP_HISTORY],
                            tp_drop_request,vm_base+tp_water_owner,tp_drop_oil);
        ++tp_water_count;
        tp_water_pending=0;
        if(!(tp_water_count&(tp_water_count-1)))
            fprintf(stderr,"[tp-liquid-complete] count=%u manager=%08x\n",tp_water_count,tp_water_owner);
        WakeAllConditionVariable(&tp_water_done);
    }
    ReleaseSRWLockExclusive(&tp_water_lock);
}
