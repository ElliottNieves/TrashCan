# Use the runtime's own arithmetic helpers. Only the lifted SPUs need AVX2.
option(TP_AVX2 "Enable AVX2 for compatible SPU workloads" ON)
if(TP_AVX2)
    get_target_property(tp_sources ${PORT_TARGET} SOURCES)
    foreach(unit IN LISTS tp_sources)
        if(unit MATCHES "/spu_recomp\\.c$")
            set_property(SOURCE "${unit}" APPEND PROPERTY COMPILE_OPTIONS -mavx2 -ffp-contract=off)
        endif()
    endforeach()
endif()
function(tp_variant original localfile includes)
    get_target_property(sources ps3recomp_runtime SOURCES)
    if(NOT "${original}" IN_LIST sources)
        message(FATAL_ERROR "Missing ${original}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
    set_source_files_properties("${localfile}" TARGET_DIRECTORY ps3recomp_runtime PROPERTIES INCLUDE_DIRECTORIES "${includes}")
    list(REMOVE_ITEM sources "${original}")
    set_property(TARGET ps3recomp_runtime PROPERTY SOURCES "${sources};${localfile}")
endfunction()
function(tp_edit before after)
    string(FIND "${src}" "${before}" offset)
    if(offset EQUAL -1)
        message(FATAL_ERROR "Review upstream code for ${before}")
    endif()
    string(REPLACE "${before}" "${after}" src "${src}")
    set(src "${src}" PARENT_SCOPE)
endfunction()
set(spudir "${PS3RECOMP_DIR}/runtime/spu")
file(READ "${spudir}/spurs_job.c" src)
tp_edit("#include \"spu_coherency.h\"" "#include \"${CMAKE_CURRENT_LIST_DIR}/water_sample.h\"\n#include \"spu_coherency.h\"")
# The context initializer already clears a full 256 KiB store. Populate it
# directly. Preserve the post-job LS snapshot for the guest read syscall.
tp_edit("    spu_context ctx;\n    spu_context_init(&ctx, 0);\n    ctx.image_id = image_id;\n    memcpy(ctx.ls, ls, SPU_LS_SIZE);" "")
tp_edit("    uint8_t* ls = (uint8_t*)calloc(1, SPU_LS_SIZE);\n    if (!ls) return -1;" [=[
    tp_stamp(0);
    int tp_slot=tp_private_job?-1:tp_acquire_store();
    tp_grid_scratch *tp_work=tp_private_job?tp_begin_grid(size_bin,n_cache):NULL;
    // A fixed local context probes 66 stack pages on every Windows job.
    // Keep the full, per-call fallback only for jobs without reusable storage.
    spu_context *tp_ctx;
    if(tp_work)tp_ctx=&tp_work->ctx;
    else if(tp_slot>=0)tp_ctx=&tp_stores[tp_slot].ctx;
    else tp_ctx=(spu_context*)__builtin_alloca(sizeof(spu_context));
    if(!tp_work)tp_reset_for_image(tp_ctx,size_bin);
    tp_ctx->image_id=image_id;
    uint8_t* ls=tp_ctx->ls;
]=])
tp_edit("        memcpy(ls + io_cur, vm_base + eal, sz);" [=[        if(tp_water_current)tp_water_input(tp_water_current,ls+io_cur,vm_base+eal,eal,sz);
        else memcpy(ls + io_cur, vm_base + eal, sz);
        if(tp_work && (sz&15u))tp_grid_input_pad(ls,io_cur+sz);]=])
tp_edit("    /* ---- context + descriptor, parked above" [=[    if(tp_work)tp_finish_grid_input(tp_work,io_ls,io_cur);
    /* ---- context + descriptor, parked above]=])
tp_edit("    free(ls);" "")
tp_edit("static uint8_t  s_job_ls[" "__declspec(thread) int tp_private_job;\nstatic uint8_t  s_job_ls[")
tp_edit("const uint8_t* spurs_job_ls_for_handle(uint32_t handle)" "#include \"${CMAKE_CURRENT_LIST_DIR}/job_store.inc\"\nconst uint8_t* spurs_job_ls_for_handle(uint32_t handle)")
tp_edit("    if (!s_job_ls_valid || !handle || handle != g_spurs_job_ls_handle) return 0;\n    return s_job_ls;" "    return tp_read_store(handle);")
tp_edit("    memcpy(s_job_ls, ctx.ls, SPU_LS_SIZE);" "")
tp_edit("    s_job_ls_valid = 1;" "")
tp_edit("    spu_run_with_halt(entry, &ctx);" [=[
    extern void tp_run_grid_job(void (*fn)(spu_context*), spu_context*);
    // This image uses one synchronous MFC engine per invocation. Avoid
    // registering it in the shared context list for each channel access.
    static __declspec(thread) int tp_local_mfc=-1;
    int tp_own_mfc=tp_private_job;
    if(!tp_private_job && image_id==309104537 && ea_bin==0x664d80 && size_bin==81408) {
        if(tp_local_mfc<0) {
            tp_local_mfc=getenv("TP_LOCAL_MFC")!=NULL;
            if(tp_local_mfc)fprintf(stderr,"[tp-mfc] local 664d80 tid=%lu\n",GetCurrentThreadId());
        }
        tp_own_mfc=tp_local_mfc;
    }
    if (tp_own_mfc) tp_run_grid_job(entry,&ctx);
    else spu_run_with_halt(entry,&ctx);
]=])
tp_edit("    spu_mfc_release(&ctx);" "    if (!tp_own_mfc) spu_mfc_release(&ctx);")
tp_edit("    { extern void spu_mfc_release(spu_context*); spu_mfc_release(&ctx); }" "")
tp_edit("    spu_coh_unregister(&ctx);" "    if (!tp_private_job || ctx.coh_listed || ctx.coh_live_counted) spu_coh_unregister(&ctx);\n    if (!tp_private_job) tp_publish_store(tp_slot,ls);")
tp_edit("ctx." "tp_ctx->")
tp_edit("&ctx" "tp_ctx")
tp_edit("if (!tp_private_job) tp_publish_store(tp_slot,ls);" "if (tp_work) tp_end_grid(tp_work,io_cur,p);\n    if (!tp_private_job) tp_publish_store(tp_slot,ls);")
tp_edit("int spu_run_spurs_job(spu_lifted_entry_fn entry," [=[
__declspec(thread) LONGLONG tp_job_begin;
extern __declspec(thread) LONGLONG tp_phase[6];
static inline void tp_stamp(unsigned i) {
    if(tp_job_begin) {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        tp_phase[i]+=now.QuadPart-tp_job_begin;
        tp_job_begin=now.QuadPart;
    }
}
int spu_run_spurs_job(spu_lifted_entry_fn entry,
]=])
tp_edit("    memcpy(ls, vm_base + ea_bin, size_bin);" "    tp_stamp(1);\n    memcpy(ls, vm_base + ea_bin, size_bin);\n    tp_stamp(2);")
tp_edit("    if (tp_own_mfc) tp_run_grid_job(entry,tp_ctx);"
        "    tp_stamp(3);\n    if (tp_own_mfc) tp_run_grid_job(entry,tp_ctx);")
tp_edit("    else spu_run_with_halt(entry,tp_ctx);" "    else spu_run_with_halt(entry,tp_ctx);\n    tp_stamp(4);")
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
    include("${CMAKE_CURRENT_LIST_DIR}/stage_job.cmake")
    if(NOT TP_AVX2)
        set(src "#define TP_SSE_STORE 1\n${src}")
    endif()
endif()
tp_edit("tp_private_job?-1:tp_acquire_store();" "(tp_private_job || (tp_water_current && tp_water_current->replay))?-1:tp_acquire_store();")
tp_edit("if (!tp_private_job) tp_publish_store(tp_slot,ls);" "if (!tp_private_job && !(tp_water_current && tp_water_current->replay)) tp_publish_store(tp_slot,ls);")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/tp_job.c" "${src}")
tp_variant("${spudir}/spurs_job.c" "${CMAKE_CURRENT_BINARY_DIR}/tp_job.c" "${spudir}")
# A synchronous job owns its MFC from entry until the halt handler
# returns. Other contexts, including nested work, retain normal lookup.
include("${CMAKE_CURRENT_LIST_DIR}/fifo_publish.cmake")
file(READ "${spudir}/spu_channels.c" src)
tp_edit("#include \"spu_dma.h\"" "#include \"tp_dma.h\"")
tp_edit("static mfc_engine* mfc_for(spu_context* ctx)\n{" [=[
static SPU_TLS spu_context *tp_active_grid_ctx;
static SPU_TLS mfc_engine *tp_active_grid_engine;
void tp_run_grid_job(void (*fn)(spu_context*), spu_context* ctx) {
    mfc_engine engine;
    mfc_engine_init(&engine);
    spu_context* prev_ctx=tp_active_grid_ctx;
    mfc_engine* prev_engine=tp_active_grid_engine;
    tp_active_grid_ctx=ctx;
    tp_active_grid_engine=&engine;
    spu_run_with_halt(fn,ctx);
    tp_active_grid_engine=prev_engine;
    tp_active_grid_ctx=prev_ctx;
}
static mfc_engine* mfc_for(spu_context* ctx)
{
    if (ctx && ctx==tp_active_grid_ctx) return tp_active_grid_engine;
]=])
foreach(op "mfc_channel_write(mfc_for(ctx), ctx, channel, v);" "v = mfc_channel_read(mfc_for(ctx), ctx, channel);")
    tp_edit("        ${op}" "        { extern __declspec(thread) LONGLONG tp_job_begin,tp_mfc_time;
          LARGE_INTEGER start,stop;
          if(tp_job_begin)QueryPerformanceCounter(&start);
          ${op}
          if(tp_job_begin){QueryPerformanceCounter(&stop);tp_mfc_time+=stop.QuadPart-start.QuadPart;} }")
endforeach()
if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND WIN32)
    include("${CMAKE_CURRENT_LIST_DIR}/hk_atomic.cmake")
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/tp_channels.c" "${src}")
if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND CMAKE_SIZEOF_VOID_P EQUAL 8 AND WIN32)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/hk_stat_variant.py")
    execute_process(COMMAND python -B "${CMAKE_CURRENT_LIST_DIR}/hk_stat_variant.py"
                    --install "${CMAKE_CURRENT_BINARY_DIR}" COMMAND_ERROR_IS_FATAL ANY)
endif()
tp_variant("${spudir}/spu_channels.c" "${CMAKE_CURRENT_BINARY_DIR}/tp_channels.c" "${spudir}")

# In quiet mode suppress successful high-rate task chatter. Keep audio worker
# lifetime, faults, misses and unsuccessful returns observable.
file(READ "${spudir}/spu_workload.c" src)
tp_edit("int spu_taskset_wait_signal(uint32_t taskset_ea, uint32_t taskId)\n{" "#include \"${CMAKE_CURRENT_LIST_DIR}/mixer_worker.inc\"\nint spu_taskset_wait_signal(uint32_t taskset_ea, uint32_t taskId)\n{\n    tp_audio_round(taskset_ea,taskId);")
tp_edit("s_wait_exit_ms = ps3_ms_now();" [=[s_wait_exit_ms = ps3_ms_now();
      if(tp_trace_worker==1){
          LARGE_INTEGER q; QueryPerformanceCounter(&q);tp_worker_out=q.QuadPart;
      }]=])
tp_edit("fprintf(stderr, \"[taskset] start task %u of taskset" "if (ps3_log_verbose()) fprintf(stderr, \"[taskset] start task %u of taskset")
tp_edit("    enum { SLOTS = 8 };" [=[
    // This large image is used hundreds of times on each chain per frame.
    // Reuse its identity only after comparing every byte. A changed byte
    // always triggers a fresh fingerprint, including on the same pointer.
    extern uint8_t *vm_base;
    if(n==81408 && vm_base && image==vm_base+0x664d80) {
        extern void *tp_scratch(unsigned);
        typedef struct {uint64_t id,valid; uint8_t data[81408];} tp_image_cache;
        tp_image_cache *cache=(tp_image_cache*)tp_scratch(2);
        if(!cache)return spu_workload_fingerprint(image,n);
        uint8_t *last=cache->data;
        int valid=cache->valid!=0;
        if(!valid || memcmp(last,image,n)) {
            memcpy(last,image,n);
            cache->id=spu_workload_fingerprint(last,n);
            cache->valid=1;
        }
        return cache->id;
    }
    enum { SLOTS = 8 };
]=])
if(TP_AVX2 AND CMAKE_C_COMPILER_ID MATCHES "Clang")
    tp_edit("#include \"spu_workload.h\"" "#include \"spu_workload.h\"\n#include \"${CMAKE_CURRENT_LIST_DIR}/worker_image.h\"")
    tp_edit("!valid || memcmp(last,image,n)" "!valid || (tp_fast_cpu ? !tp_same_worker_image(last,image) : memcmp(last,image,n))")
endif()
tp_edit("int spu_workload_dispatch_job(const uint8_t* image, uint32_t image_size," [=[
// Each validated grid list has a single immutable image. Resolve it once
// before submitting work. A miss falls back to the ordinary dispatcher.
spu_lifted_entry_fn tp_grid_lookup(const uint8_t *image, uint32_t size, int *id) {
    uint64_t fp=spu_workload_fingerprint_cached(image,size);
    for (unsigned i=0;i<s_registry_count;++i) if(s_registry[i].fp==fp) {
        *id=s_registry[i].image_id;
        return s_registry[i].fn;
    }
    return NULL;
}
int spu_workload_dispatch_job(const uint8_t* image, uint32_t image_size,
]=])
tp_edit("fprintf(stderr, \"[taskset] built SpursTasksetContext" "if (ps3_log_verbose()) fprintf(stderr, \"[taskset] built SpursTasksetContext")
tp_edit("fprintf(stderr, \"[spu_workload] async image=%d RETURNED" "if (rc || j->image_id==380810790 || ps3_log_verbose()) fprintf(stderr, \"[spu_workload] async image=%d RETURNED")
tp_edit("fprintf(stderr,\n        \"[spu_workload] dispatch HIT (async)" "if (image_id==380810790 || ps3_log_verbose()) fprintf(stderr,\n        \"[spu_workload] dispatch HIT (async)")
tp_edit("} spu_async_job;" "    int64_t tp_submitted;\n} spu_async_job;")
tp_edit("    spu_async_run((spu_async_job*)p);" [=[
    spu_async_job *task=(spu_async_job*)p;
    int64_t tp_begin=tp_stamp();
    unsigned tp_image=task->image_id;
    unsigned tp_task_number=task->taskid;
    tp_record(task->tp_submitted,8,tp_image,0,tp_task_number);
    spu_async_run(task);
    tp_record(tp_begin,9,tp_image,0,tp_task_number);
]=])
tp_edit("int spu_workload_dispatch_async(const uint8_t* image," "#include \"${CMAKE_CURRENT_LIST_DIR}/task_threads.inc\"\n#include \"${CMAKE_CURRENT_LIST_DIR}/havok_cache.inc\"\nint spu_workload_dispatch_async(const uint8_t* image,")
set(tp_async_header [=[int spu_workload_dispatch_async(const uint8_t* image, uint32_t image_size,
                                uint32_t args_ea)
{
    if (!image || image_size == 0) return 0;

    uint64_t fp = ]=])
tp_edit("${tp_async_header}spu_workload_fingerprint_cached(image, image_size);" "${tp_async_header}tp_havok_fingerprint_cached(image, image_size);")
tp_edit("    HANDLE th = CreateThread(NULL, 256u << 20, spu_async_thread, j," [=[
    j->tp_submitted=tp_stamp();
    const int tp_reuse_collide=image_id==281619384 && fp==0xC0C35264244B9928ull &&
        ps3_env_once("TP_REUSE_COLLIDE");
    if(tp_reuse_collide){
        static LONG tp_seen_collide;
        if(InterlockedIncrement(&tp_seen_collide)==1)
            fprintf(stderr,"[tp-collide] args=%08x pool=%d\n",args_ea,!args_ea && !ps3_env_once("TP_FRESH_TASKS"));
    }
    if(((image_id==298404646 && fp==0xA6D1C34412A16AA3ull) || tp_reuse_collide) && !args_ea &&
       !ps3_env_once("TP_FRESH_TASKS") && tp_launch_task(j))return 1;
    HANDLE th = CreateThread(NULL, 256u << 20, spu_async_thread, j,
]=])
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
    include("${CMAKE_CURRENT_LIST_DIR}/stage_workload.cmake")
    if(NOT TP_AVX2)
        set(src "#define TP_SSE_STORE 1\n${src}")
    endif()
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/tp_workload.c" "#include \"${CMAKE_CURRENT_LIST_DIR}/delivery.h\"\n${src}")
tp_variant("${spudir}/spu_workload.c" "${CMAKE_CURRENT_BINARY_DIR}/tp_workload.c" "${spudir}")
