// At the serial dispatcher, excluding optimized grid edges. When sampling
// against serial, replayed jobs ARE included. Profile with CompareEvery=0.
    extern __declspec(thread) int tp_edge_simd;
    extern u32 cellGcm_flip_request_count(void);
    static __declspec(thread) int trace_jobs=-1;
    if(trace_jobs<0) trace_jobs=getenv("TP_GRID_PROFILE")!=NULL;
    LARGE_INTEGER start_job;
    extern void tp_report_worker(u32,u32);
    extern __declspec(thread) LONGLONG tp_job_begin,tp_phase[6];
    if(trace_jobs && !tp_edge_simd) {
        QueryPerformanceCounter(&start_job);
        tp_job_begin=ea_bin==0x664d80?start_job.QuadPart:0;
    }
    static __declspec(thread) int stall_workers=-1;
    if(stall_workers<0)stall_workers=getenv("TP_STALLS")!=NULL;
    int64_t tp_begin_worker=stall_workers && ea_bin==0x664d80?tp_stamp():0;
    extern __declspec(thread) u32 tp_dispatch_bin;
    u32 prior_bin=tp_dispatch_bin;
    tp_dispatch_bin=ea_bin;
    spu_workload_dispatch_job(vm_base + ea_bin, size_bin, job_ea, size_desc);
    tp_dispatch_bin=prior_bin;
    if(tp_begin_worker) {
        // Exact sum of dispatch durations per thread, grouped by the guest
        // request visible on return. The row itself is emitted one flip later.
        int64_t stop=tp_stamp();
        if(stop) {
            static __declspec(thread) u32 last_request, count, cpus;
            static __declspec(thread) int64_t used;
            u32 request=cellGcm_flip_request_count();
            if(last_request!=request){
                if(count)tp_record(stop,16,(count<<16)|last_request,(unsigned)used,cpus);
                used=0;cpus=0;count=0;last_request=request;
            }
            unsigned cpu=GetCurrentProcessorNumber();
            if(cpu<32)cpus|=1u<<cpu;
            used+=stop-tp_begin_worker;
            count++;
        }
    }
    if(trace_jobs && !tp_edge_simd) {
        typedef struct {u32 bin,calls;LONGLONG ticks;} job_cost;
        static __declspec(thread) job_cost costs[32];
        static __declspec(thread) u32 begin_flip;
        LARGE_INTEGER stop_job;
        QueryPerformanceCounter(&stop_job);
        if(tp_job_begin) {
            tp_phase[5]+=stop_job.QuadPart-tp_job_begin;
            tp_job_begin=0;
        }
        u32 flip=cellGcm_flip_request_count();
        if(flip-tp_detail_first<30u && ea_bin==0x664d80) {
            static __declspec(thread) int trace_span=-1;
            static __declspec(thread) LONGLONG first,last;
            static __declspec(thread) u32 group;
            if(trace_span<0)trace_span=getenv("TP_TIMELINE")!=NULL;
            if(trace_span){
                if(first && (group!=flip || start_job.QuadPart-last>2000)){
                    fprintf(stderr,"[tp-span] %u %lu jobCluster %lld %lld\n",group,GetCurrentThreadId(),first,last);
                    first=0;
                }
                if(!first){first=start_job.QuadPart;group=flip;}
                last=stop_job.QuadPart;
            }
        }
        if(!begin_flip)begin_flip=flip;
        for(int i=0;i<32;i++) {
            if(costs[i].bin && costs[i].bin!=ea_bin)continue;
            costs[i].bin=ea_bin;
            costs[i].calls++;
            costs[i].ticks+=stop_job.QuadPart-start_job.QuadPart;
            break;
        }
        if(flip-begin_flip>=120) {
            if(tp_phase[4])tp_report_worker(begin_flip,flip);
            LARGE_INTEGER freq;
            QueryPerformanceFrequency(&freq);
            for(int i=0;i<32 && costs[i].bin;i++) {
                double ms=1000.*costs[i].ticks/(freq.QuadPart*(double)(flip-begin_flip));
                fprintf(stderr,"[serial-job] thread=%lu frames=%u..%u bin=%x calls=%u ms_per_flip=%.3f\n",
                    GetCurrentThreadId(),begin_flip,flip,costs[i].bin,costs[i].calls,ms);
            }
            memset(costs,0,sizeof(costs));
            begin_flip=flip;
        }
    }
