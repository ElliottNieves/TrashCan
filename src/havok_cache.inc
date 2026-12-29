/* NPUA80247. The first PT_LOAD maps file offset 0 at guest 0x10000.
 * These sizes include the ELF tables. Only the async task dispatcher
 * uses this cache. The local store and the guest image stay untouched. */
#define TP_COLLIDE_EA    0x00685d00u
#define TP_INTEGRATE_EA  0x006a9600u
#define TP_COLLIDE_SIZE   145620u
#define TP_INTEGRATE_SIZE  94108u
#define TP_COLLIDE_FP    UINT64_C(0xc0c35264244b9928)
#define TP_INTEGRATE_FP  UINT64_C(0xa6d1c34412a16aa3)

/* State 0 is empty, 1 is a single writer, 2 is published and immutable.
 * A caller racing initialization computes its own fingerprint. It never
 * waits for the other thread or reads an unpublished copy. A changed
 * guest byte triggers the normal full-image fingerprint, with no update
 * of the validated reference and no assumption of a fixed guest image. */
static uint64_t tp_havok_exact_image(const uint8_t *image,size_t size,
                                     volatile LONG *state,uint8_t *copy,
                                     uint64_t expected){
    LONG previous=InterlockedCompareExchange(state,1,0);
    if(previous==0){
        memcpy(copy,image,size);
        uint64_t fp=spu_workload_fingerprint(copy,size);
        if(fp!=expected){
            InterlockedExchange(state,0);
            return fp;
        }
        InterlockedExchange(state,2);
    }else if(previous!=2){
        return spu_workload_fingerprint(image,size);
    }
    if(!memcmp(copy,image,size))return expected;
    return spu_workload_fingerprint(image,size);
}

static uint64_t tp_havok_fingerprint_cached(const uint8_t *image,size_t size){
    extern uint8_t *vm_base;
    static volatile LONG collision_state,integration_state;
    static uint8_t collision[TP_COLLIDE_SIZE],integration[TP_INTEGRATE_SIZE];
    if(vm_base && (size==TP_COLLIDE_SIZE || size==TP_INTEGRATE_SIZE)){
        const char *flag=ps3_env_once("TP_HAVOK_CACHE");
        if(flag && flag[0]=='1' && !flag[1]){
            if(size==TP_COLLIDE_SIZE && image==vm_base+TP_COLLIDE_EA)
                return tp_havok_exact_image(image,size,&collision_state,collision,TP_COLLIDE_FP);
            if(size==TP_INTEGRATE_SIZE && image==vm_base+TP_INTEGRATE_EA)
                return tp_havok_exact_image(image,size,&integration_state,integration,TP_INTEGRATE_FP);
        }
    }
    return spu_workload_fingerprint_cached(image,size);
}
