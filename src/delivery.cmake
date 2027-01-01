# Keep the translated code and upstream checkout intact.
target_sources(${PORT_TARGET} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/delivery.cpp")
foreach(module IN ITEMS ppu_loader ppu_hle)
    set(base "${PS3RECOMP_DIR}/runtime/ppu")
    set(original "${base}/${module}.cpp")
    set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_${module}.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
    file(READ "${original}" src)
    if(module STREQUAL "ppu_loader")
        # Only specialise the reviewed runtime. A changed dispatcher may have
        # new trace hooks, register handling or virtual call stack semantics.
        set(tp_entry "extern \"C\" void ps3_indirect_call(ppu_context* ctx)\n{")
        string(FIND "${src}" "${tp_entry}" tp_begin)
        string(FIND "${src}" "    /* Garbage virtual-call guard" tp_end)
        if(tp_begin GREATER_EQUAL 0 AND tp_end GREATER tp_begin)
            math(EXPR tp_len "${tp_end} - ${tp_begin}")
            string(SUBSTRING "${src}" ${tp_begin} ${tp_len} tp_original)
            string(SHA256 tp_digest "${tp_original}")
            if(tp_digest STREQUAL "f8c066e9b7bfe9a4230ddda8d6ab119f4a5ee48a9f36abb1c147834ad451de5d")
                tp_edit("${tp_entry}" "#include \"${CMAKE_CURRENT_LIST_DIR}/indirect.inc\"\nstatic void tp_dispatch_full(ppu_context* ctx)\n{")
                message(STATUS "PPU callback dispatch enabled")
            endif()
        endif()
        tp_edit("void vm_write8 (uint64_t a, uint8_t  v) {" "#include \"${CMAKE_CURRENT_LIST_DIR}/flag_watch.inc\"\nvoid vm_write8 (uint64_t a, uint8_t  v) {")
        tp_edit("      /* The gcm put word, after the store has landed:" "      if((uint32_t)a==VM_HLE_INJECT_BASE+200u*16u){tp_record(tp_stamp(),13,200,0,_v);tp_hint_write(0);}\n      /* The gcm put word, after the store has landed:")
        tp_edit("      /* The gcm put word, after the store has landed:" "      if((uint32_t)a==VM_HLE_INJECT_BASE+201u*16u){tp_record(tp_stamp(),21,201,0,_v);if(_v==7)tp_hint_write(1); if(_v==1)tp_stage_progress();}\n      /* The gcm put word, after the store has landed:")
        tp_edit("    uint64_t num = ctx->gpr[11];" "    uint64_t num = ctx->gpr[11];\n    TpCall tp_trace{tp_stamp(),0,unsigned(num),unsigned(ctx->lr),unsigned(ctx->gpr[3])};")
        tp_edit("          cellGcm_put_on_store();" "          tp_record(tp_stamp(),2,0,0,_v);\n          cellGcm_put_on_store();")
        tp_edit("    TpCall tp_trace{tp_stamp(),0," [=[
    // US 01.00 func_00071EF8 checks label 200 before each 500 us sleep.
    // Only signal the existing walker. Preserve the syscall and guest recheck.
    TpPatchWait tp_polling(num==141 && ((ctx->lr==0x71f40 && ctx->gpr[3]==500) ||
                                      (ctx->lr==0x72420 && ctx->gpr[3]==50)));
    if(num==141 && ctx->lr==0x71f40 && ctx->gpr[3]==500)tp_label_wait();
    if(num==141 && tp_flag_trace)tp_watch_sleep(ctx);
    if(num==141 && ctx->lr==0x72420 && ctx->gpr[3]==50)tp_gate_wait();
    if(num==141 && ctx->lr==0x7211c && ctx->gpr[3]==50)tp_count_clock(4);
    TpCall tp_trace{tp_stamp(),0,]=])
    else()
        tp_edit("    if (const hle_fast_fn f = hle_fast(nid)) {" [=[
    if(nid==0x723bbc7e && ctx->lr==0x7211c)tp_count_clock(2);
    if(ctx->lr==0x72088)tp_count_clock(3);
    if(nid==0x25c107e6 && ctx->lr==0x7233c){tp_count_clock(5);tp_observe_ppu();}
    TpCall tp_trace{tp_stamp(),1,nid,unsigned(ctx->lr),unsigned(ctx->gpr[3])};
    if (const hle_fast_fn f = hle_fast(nid)) {]=])
    endif()
    file(WRITE "${local}" "#include \"${CMAKE_CURRENT_LIST_DIR}/delivery.h\"\n${src}")
    get_target_property(units ${PORT_TARGET} SOURCES)
    if(NOT "${original}" IN_LIST units)
        message(FATAL_ERROR "Review PPU sources for ${module}")
    endif()
    list(REMOVE_ITEM units "${original}")
    set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${units};${local}")
    set_source_files_properties("${local}" PROPERTIES INCLUDE_DIRECTORIES "${base}")
endforeach()
set(base "${PS3RECOMP_DIR}/runtime/syscalls")
set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_timer.c")
file(READ "${base}/sys_timer.c" src)
tp_edit("        if (s_wait_us > 0 && usec >= (uint64_t)s_wait_us) {" [=[
        // Use the runtime's existing yield-to-QPC path for selected
        // half-millisecond waits. Preserve the requested guest delay.
        static __declspec(thread) int precise_poll=-1;
        if(precise_poll<0)precise_poll=getenv("TP_PRECISE_POLL")!=NULL;
        // The two late scene flag loops ask for 520 us. Timers at
        // these sites often returned after 1 ms. Preserve the full
        // requested interval and the original flag reload on return.
        const int use_qpc=precise_poll && (
            (usec==500 && (ctx->lr==0x43144 || ctx->lr==0x43ac0 || ctx->lr==0x43afc ||
                           ctx->lr==0x43f84 || ctx->lr==0x71f40)) ||
            (usec==520 && (ctx->lr==0x6aef8 || ctx->lr==0x6ba90)));
        extern int tp_hint_sleep(unsigned);
        if (!use_qpc && usec==500 &&
            (ctx->lr==0x71f40 || ctx->lr==0x6d938 || ctx->lr==0x6d950) &&
            tp_hint_sleep(ctx->lr!=0x71f40))return CELL_OK;
        if (!use_qpc && s_wait_us > 0 && usec >= (uint64_t)s_wait_us) {
]=])
file(WRITE "${local}" "${src}")
tp_variant("${base}/sys_timer.c" "${local}" "${base}")
set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_event.c")
file(READ "${base}/sys_event.c" src)
tp_edit("    WakeConditionVariable(&q->not_empty);" "    tp_record(tp_stamp(),6,(unsigned)(q-g_sys_event_queues)+1,q->count,(unsigned)evt->source);\n    WakeConditionVariable(&q->not_empty);")
tp_edit("    q->count--;\n\n    q->waiters--;" "    q->count--;\n    tp_record(tp_stamp(),7,queue_id,q->count,(unsigned)evt.source);\n\n    q->waiters--;")
file(WRITE "${local}" "#include \"${CMAKE_CURRENT_LIST_DIR}/delivery.h\"\n${src}")
tp_variant("${base}/sys_event.c" "${local}" "${base}")

set(base "${PS3RECOMP_DIR}/libs/video")
set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_gcm.c")
file(READ "${base}/cellGcmSys.c" src)
tp_edit("void gcm_note_spu_put(u32 ea, u32 size)\n{" [=[
// Observe only a transfer that covers the waiting instruction. The hook
// is called by the runtime after the transfer. Even a stale signal merely
// wakes the normal reader, which fetches and decodes the command itself.
static _Atomic(u32) tp_park_ea;
static _Atomic(int) tp_patch_waiters;
static _Atomic(int) tp_patch_logged;
static _Atomic(int) tp_urgent;
void tp_patch_wait(int entering) {
    atomic_fetch_add_explicit(&tp_patch_waiters,entering?1:-1,memory_order_relaxed);
}
__declspec(thread) u32 tp_dispatch_bin;
static __declspec(thread) int tp_park_mode = -1;
void gcm_note_spu_put(u32 ea, u32 size)
{
    u32 watch=atomic_load_explicit(&tp_park_ea,memory_order_acquire);
    if (watch && size>=4 && watch-ea<=size-4) {
        int64_t time=tp_stamp();
        if(time)tp_record(time,28,watch,tp_dispatch_bin,size);
        static __declspec(thread) int wake=-1;
        if(wake<0){
            const char *mode=getenv("TP_PATCH_WAKE");
            wake=!mode?0:mode[0]=='w'?2:1;
        }
        if(atomic_load_explicit(&tp_urgent,memory_order_relaxed) || wake==1 || (wake==2 && atomic_load_explicit(&tp_patch_waiters,memory_order_relaxed)>0)){
            gcm_walker_wake();
            if(time)tp_record(time,30,watch,tp_dispatch_bin,size);
            if(!atomic_load_explicit(&tp_patch_logged,memory_order_relaxed) &&
               !atomic_exchange_explicit(&tp_patch_logged,1,memory_order_relaxed))
                fprintf(stderr,"[tp-patch] mode=%d first transfer wake\n",wake);
        }
    }
]=])
tp_edit("void gcm_note_spu_put(u32 ea, u32 size)\n{" "#include \"${CMAKE_CURRENT_LIST_DIR}/fifo_publish.inc\"\nvoid gcm_note_spu_put(u32 ea, u32 size)\n{")
tp_edit("        u32 w = vm_read32(ea);\n        /* Only remember offsets BELOW put" "        u32 w = ps3_bswap32(__atomic_load_n((const u32*)vm_ptr8(ea),__ATOMIC_ACQUIRE));\n        /* Only remember offsets BELOW put")
tp_edit("budget > 0 && !vm_read32(nea)" "budget > 0 && !__atomic_load_n((const u32*)vm_ptr8(nea),__ATOMIC_ACQUIRE)")
tp_edit("    /* The words behind `put` were stored by another thread" [=[
    // Mode 2 observes only the short timeline. It never requests an SPU wake.
    if(tp_park_mode<0)tp_park_mode=(getenv("TP_STALLS") || getenv("TP_PATCH_WAKE") || getenv("TP_TAIL_WAKE")) ? 1 :
                                    (getenv("TP_TIMELINE") ? 2 : 0);
    u32 tp_resume_ea=tp_park_mode ? atomic_load_explicit(&tp_park_ea,memory_order_relaxed) : 0;
    /* The words behind `put` were stored by another thread]=])
tp_edit("        /* Only remember offsets BELOW put" [=[
        if(tp_resume_ea){
            tp_record(tp_stamp(),29,ea,s_fifo_getoff,w);
            atomic_store_explicit(&tp_park_ea,0,memory_order_release);
            tp_resume_ea=0;
        }
        /* Only remember offsets BELOW put]=])
tp_edit("              if (tgt == s_fifo_getoff) {" [=[
              if (tgt == s_fifo_getoff) {
                  if(tp_park_mode){
                      int64_t time=tp_stamp();
                      if(time || tp_park_mode==1){
                          atomic_store_explicit(&tp_urgent,tp_tail_wake(),memory_order_relaxed);
                          atomic_store_explicit(&tp_park_ea,ea,memory_order_release);
                          tp_record(time,27,ea,s_fifo_getoff,w);
                      }
                  }
]=])
tp_edit("void cellGcm_fifo_kick_wait(unsigned ms)" [=[
/* Last actual drain on this ticker only. The optional retry never
   modifies the consumer pointer, jump word or semaphore. */
static __declspec(thread) int tp_fifo_parked;
unsigned tp_fifo_delay(unsigned ms) {
    static __declspec(thread) int retry=-1;
    if(!tp_fifo_parked || ms<=1)return ms;
    if(retry<0) {
        retry=getenv("TP_PARK_RETRY")!=NULL;
        if(retry)fprintf(stderr,"[tp-park] retry after 1 ms\n");
    }
    return retry?1:ms;
}
void cellGcm_fifo_kick_wait(unsigned ms)]=])
tp_edit("    /* Walker watchdog. Everything above recovers" [=[
    tp_fifo_parked=s_park_pass && s_fifo_getoff!=put;
    if(tp_fifo_parked){
        extern void tp_park_submit_ready(void);
        tp_park_submit_ready();
    }
    {
        int64_t t=tp_stamp();
        if(t) {
            unsigned reason=s_park_pass?1:s_sema_blocked_pass?2:s_report_hold_pass?3:
                !strcmp(why,"flip")?4:!strcmp(why,"no-io-mapping")?5:
                s_fifo_getoff==put?0:budget<=0?6:7;
            tp_record(t,26,reason,s_fifo_getoff,put);
        }
    }
    /* Walker watchdog. Everything above recovers]=])
tp_edit("    /* GCM_CTXDBG=1: which context the title is actually driving." [=[
    /* Record the actual acquired pointer without an extra guest read. */
    tp_record(tp_stamp(),23,0,s_fifo_getoff,put);
    /* GCM_CTXDBG=1: which context the title is actually driving.]=])
# The native frame clock already supplies VBlank ticks. The SDK's fallback
# advances the count on reads too, so a fast PPU can finish a two-blank
# wait in one blank. Keep the game's original counter test and sleep loop.
tp_edit("static u32 s_vblank_count = 0;" "static _Atomic u32 s_vblank_count = 0;")
tp_edit("void cellGcmTickVBlank(void) { s_vblank_count++;" "void cellGcmTickVBlank(void) { tp_record(tp_stamp(),15,0,0,0); tp_count_clock(0); s_vblank_count++;")
tp_edit("    /* Approximate: increment each time queried (games use this for timing) */
    return s_vblank_count++;" "    tp_count_clock(1);\n    return atomic_load_explicit(&s_vblank_count,memory_order_relaxed);")
tp_edit("    if ((m == 0x1D70u || m == 0x1D74u) && !gcm_get_eq_put())" [=[
    if(m == 0x1D70u || m == 0x1D74u){
        extern void tp_field_release(void);
        const int64_t release=tp_stamp();
        tp_field_release();
        if(release)tp_record(release,31,m,end_off,v);
    }
    if ((m == 0x1D70u || m == 0x1D74u) && !gcm_get_eq_put())]=])
string(APPEND src [=[
/* Non-consuming check for the ticker. Leave the original locked
 * gcm_flip_executed_take and completion sequence as the only owners. */
int tp_existing_flip(void){
    FLIP_LOCK();
    const int ready=s_flip_pending || s_flip_direct_pending ||
                    s_fifo_flips_reached!=s_fifo_flips_completed;
    FLIP_UNLOCK();
    return ready;
}
]=])
string(APPEND src "\nvoid tp_label_wait(void){static int on=-1; if(on<0)on=getenv(\"TP_WAKE_LABEL\")!=NULL; if(on)gcm_walker_wake();}\n")
# Publish the direct RESC marker and the request serial under a single
# lock. The earlier ResetFlipStatus can already have WAITING set on the
# old serial, so a ticker must never consume a new marker with that serial.
tp_edit([=[    if (!in_fifo) {
        gcm_set_current_display_buffer(bufferId);
        s_flip_pending = 1;   /* ticker: present BEFORE the next drain */
        s_flip_request_count++;
        s_flip_direct_pending = 1;
    }
    /* Flip requested but not yet shown: a subsequent cellGcmSetWaitFlip blocks
     * until the present thread's cellGcmTickFlip marks it done (vsync). */
    FLIP_LOCK();
    s_flip_status = CELL_GCM_FLIP_STATUS_WAITING;
    s_flip_req_seq++;
    FLIP_UNLOCK();]=] [=[    if (!in_fifo) gcm_set_current_display_buffer(bufferId);
    FLIP_LOCK();
    s_flip_status = CELL_GCM_FLIP_STATUS_WAITING;
    s_flip_req_seq++;
    tp_request_time(s_flip_req_seq);
    if (!in_fifo) {
        s_flip_pending = 1;
        s_flip_direct_pending = 1;
        s_flip_request_count++;
    }
    tp_record(tp_stamp(),10,s_flip_req_seq,0,0);
    FLIP_UNLOCK();]=])
tp_edit([=[    int v = s_flip_pending;
    s_flip_pending = 0;
    return v;]=] [=[    FLIP_LOCK();
    int v = s_flip_pending;
    s_flip_pending = 0;
    FLIP_UNLOCK();
    return v;]=])
tp_edit("    s_flip_req_seq++;\n    FLIP_UNLOCK();" "    s_flip_req_seq++;\n    tp_request_time(s_flip_req_seq); tp_record(tp_stamp(),10,s_flip_req_seq,0,0);\n    FLIP_UNLOCK();")
tp_edit("    if (waiting) GCM_PENDING_SET(2);" "    if (waiting) { GCM_PENDING_SET(2); tp_report_latch(cellGcm_flip_request_count()); }")
tp_edit("if (waiting) { s_flip_tick_seq = s_flip_req_seq;" "if (waiting) { tp_latch_time(s_flip_req_seq); tp_record(tp_stamp(),11,s_flip_req_seq,0,0); s_flip_tick_seq = s_flip_req_seq;")
tp_edit("void cellGcmSetWaitFlip(void)\n{" [=[
static volatile LONG tp_flip_signal;
void cellGcmSetWaitFlip(void)
{
    // A notification is only a hint. The existing sequence check still
    // owns DONE. Keep polling for adaptive mode and a bounded timeout.
    if (s_flip_pacing==0 && getenv("TP_FLIP_SIGNAL")) {
        if(!InterlockedExchange(&tp_flip_signal,1))
            fprintf(stderr,"[tp-signal] waiting for sequenced flip completion\n");
        u32 expected=CELL_GCM_FLIP_STATUS_WAITING;
        for (unsigned i=0;i<64;i++) {
            FLIP_LOCK();
            int pending=s_flip_status==expected;
            FLIP_UNLOCK();
            if(!pending)return;
            WaitOnAddress(&s_flip_status,&expected,sizeof(expected),1);
        }
        return;
    }
]=])
tp_edit([=[        FLIP_LOCK();
        if (s_flip_tick_seq == s_flip_req_seq)
            s_flip_status = CELL_GCM_FLIP_STATUS_DONE;
        FLIP_UNLOCK();]=] [=[        // A woken waiter immediately tries to acquire this same lock.
        // Publish DONE only for the matching request, then release the lock
        // before waking it. The waiter always rechecks the current status.
        FLIP_LOCK();
        const int tp_completed = s_flip_tick_seq == s_flip_req_seq;
        if (tp_completed) {
            s_flip_status = CELL_GCM_FLIP_STATUS_DONE;
            tp_record(tp_stamp(),12,s_flip_req_seq,0,0);
        }
        FLIP_UNLOCK();
        if(tp_completed && InterlockedCompareExchange(&tp_flip_signal,0,0))
            WakeByAddressAll(&s_flip_status);]=])
target_link_libraries(${PORT_TARGET} PRIVATE synchronization)
tp_edit("static void gcm_rsx_process_fifo_unlocked(void)\n{"
        "#include \"${CMAKE_CURRENT_LIST_DIR}/rsx_upload.inc\"\nstatic void gcm_rsx_process_fifo_unlocked(void)\n{")
tp_edit("    const int wdiag = gcm_word_diag();" [=[    const int wdiag = gcm_word_diag();
    static int tp_upload_mode=-1;
    if(tp_upload_mode<0)tp_upload_mode=tp_upload_config();
    const int tp_live_upload=tp_upload_mode && wdiag && rsx_live_draw_enabled() &&
                             !rsx_draw_engine_enabled();]=])
tp_edit("            static int s1_2d = -1;" [=[
            if(tp_live_upload && !subch && !type && tp_upload_window(method,count) &&
               tp_upload_page(s_fifo_getoff,count,put)){
                const u32 addr=gcm_io2ea(s_fifo_getoff+4);
                if(vm_base && tp_upload_ram(addr,VM_HLE_INJECT_BASE,ppu_vm_size)){
                    rsx_dispatch *live=tp_live_upload_target();
                    rsx_state *legacy=legacy_state_live?&s_state:NULL;
                    if(live && (tp_upload_mode==2?
                        tp_upload_checked(live,legacy,method,vm_base+addr,count):
                        tp_upload_packet(live,legacy,method,vm_base+addr,count))){
                        s_fifo_getoff+=4+count*4;
                        continue;
                    }
                }
            }
            static int s1_2d = -1;]=])
file(WRITE "${local}" "#include \"${CMAKE_CURRENT_LIST_DIR}/delivery.h\"\n${src}")
tp_variant("${base}/cellGcmSys.c" "${local}" "${base}")

# Optional deadline-aware FIFO wait. Keep catch-up, flip readiness and FIFO order.
# In paced mode measure in 1/60000 s to represent the exact host 60 Hz period.
set(original "${CMAKE_CURRENT_SOURCE_DIR}/main.cpp")
set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_clock_main.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
file(READ "${original}" src)
tp_edit("static bool alloc_guest_vm(void)" [=[
extern "C" { int tp_guest_write_watch=0; }
static bool alloc_guest_vm(void)]=])
tp_edit("    vm_base = (uint8_t*)VirtualAlloc(NULL, VM_SIZE, MEM_RESERVE, PAGE_READWRITE);" [=[
    // Track writes without protecting guest pages or changing demand commits.
    // A failed reservation falls back to the original arena and byte checks.
    const char *watch=getenv("TP_TEXTURE_WATCH");
    if(getenv("TP_TEXTURE_COMPARE") && (!watch || strcmp(watch,"0")) &&
       !GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"wine_get_version")){
        SYSTEM_INFO info={};
        GetSystemInfo(&info);
        if(info.dwPageSize==4096){
            vm_base=(uint8_t*)VirtualAlloc(NULL,VM_SIZE,MEM_RESERVE|MEM_WRITE_WATCH,PAGE_READWRITE);
            tp_guest_write_watch=vm_base!=nullptr;
        }
    }
    if(!tp_guest_write_watch)
        vm_base = (uint8_t*)VirtualAlloc(NULL, VM_SIZE, MEM_RESERVE, PAGE_READWRITE);]=])
tp_edit("static DWORD WINAPI frame_clock(LPVOID)" "extern \"C\" void tp_pace_clock(long long);\nextern \"C\" void tp_serve_flip(void);\nstatic DWORD WINAPI frame_clock(LPVOID)")
tp_edit("            cellGcmTickFlip();" "            if(!pace30 || !tp_menu_hold())cellGcmTickFlip();")
tp_edit("extern \"C\" void tp_serve_flip(void);" "extern \"C\" void tp_serve_flip(void);\nextern \"C\" int tp_menu_hold(void);")
tp_edit("            cellGcmTickVBlank();" [=[            if(pace30) tp_pace_clock(base.QuadPart+next_tick*hz.QuadPart/60000);
            if(rsx_ok && pace30)tp_serve_flip();
            cellGcmTickVBlank();]=])
tp_edit("ULONGLONG next_tick = GetTickCount64();" [=[
    const bool pace30 = getenv("TP_PACE30") != nullptr;
    const bool precise = pace30 || getenv("TP_PRECISE_CLOCK") != nullptr;
    const ULONGLONG units_per_ms = pace30 ? 60 : 1;
    LARGE_INTEGER hz{}, base{};
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&base);
    auto host_time = [&]() -> ULONGLONG {
        if(!precise) return GetTickCount64();
        LARGE_INTEGER stamp;
        QueryPerformanceCounter(&stamp);
        return (stamp.QuadPart-base.QuadPart)*(1000ULL*units_per_ms)/hz.QuadPart;
    };
    if(precise) fprintf(stderr,"[tp-deadline] deadline wait active\n");
    ULONGLONG next_tick = host_time();
]=])
tp_edit("cellGcm_fifo_kick_wait(4);\n        ULONGLONG now = GetTickCount64();" [=[
        unsigned idle_ms=4;
        if(precise) {
            ULONGLONG t=host_time();
            if(t>=next_tick) idle_ms=0;
            else if(next_tick-t<4*units_per_ms) idle_ms=(unsigned)((next_tick-t)/units_per_ms);
        }
        cellGcm_fifo_kick_wait(idle_ms);
        ULONGLONG now = host_time();
]=])
tp_edit("            next_tick += 16;" "            next_tick += pace30 ? 1000 : 16;")
get_target_property(units ${PORT_TARGET} SOURCES)
if(NOT "main.cpp" IN_LIST units AND NOT "${original}" IN_LIST units)
    message(FATAL_ERROR "Review template main source")
endif()
list(REMOVE_ITEM units "main.cpp" "${original}")
get_source_file_property(defs main.cpp COMPILE_DEFINITIONS)
set_source_files_properties("${local}" PROPERTIES COMPILE_DEFINITIONS "${defs}")
file(WRITE "${local}" "${src}")
set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${units};${local}")
macro(tp_watch_bytes)
    tp_edit("@@LOCAL(000,270,49,874d4c810267c084)@@" [=[
extern "C" __attribute__((not_tail_called)) void tp_note_store(uint32_t,uint8_t);
extern "C" const bool tp_flag_trace;
#define vm_write8(a,v) do { const uint64_t te=(uint64_t)(a); const uint8_t tv=(uint8_t)(v); vm_write8_mm(&_mm,te,tv); if(tp_flag_trace)tp_note_store((uint32_t)te,tv); } while(0)
]=])
endmacro()
set(original "${RECOMP_DIR}/ppu_recomp_001.cpp")
set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_flag_ppu.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
file(READ "${original}" src)
# The articulated actor has its own liquid and oxygen extinguish paths.
string(PREPEND src "extern \"C\" int tp_live_assist(int,int);\n")
foreach(resume IN ITEMS 0003A390 0003A3A0)
    set(off "        @@LOCAL(001,15661,46,4697f4f40f8240b3)@@\n        goto loc_${resume};")
    tp_edit("${off}" "        if(!tp_live_assist(3,0))\n    ${off}")
endforeach()
set(cool [=[        @@LOCAL(000,3757,45,64b4c3f4dd6272e0)@@
        @@LOCAL(001,6389,41,3bb7eae1672343b2)@@]=])
tp_edit("${cool}" "        if(!tp_live_assist(3,0))\n    ${cool}")
tp_watch_bytes()
include("${CMAKE_CURRENT_LIST_DIR}/ppu_hot.cmake")
file(WRITE "${local}" "${src}")
# These byte permutations only need SSSE3 and SSE4.1.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/ppu_permute.py")
    execute_process(COMMAND python -B "${CMAKE_CURRENT_LIST_DIR}/ppu_permute.py" "${local}"
                    COMMAND_ERROR_IS_FATAL ANY)
endif()
get_target_property(units ${PORT_TARGET} SOURCES)
if(NOT "${original}" IN_LIST units)
    message(FATAL_ERROR "Review generated PPU unit for flag writes")
endif()
list(REMOVE_ITEM units "${original}")
set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${units};${local}")
set_source_files_properties("${local}" PROPERTIES INCLUDE_DIRECTORIES "${RECOMP_DIR}" COMPILE_OPTIONS "-w")
set(original "${RECOMP_DIR}/ppu_recomp_003.cpp")
set(local "${CMAKE_CURRENT_BINARY_DIR}/tp_clock_ppu.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
file(READ "${original}" src)
tp_watch_bytes()
tp_edit("        @@LOCAL(003,11628,68,b935b5ea31f236ae)@@" [=[
        {
            const int64_t start=tp_flag_trace?tp_stamp():0;
            const unsigned target=(unsigned)ctx->ctr, slot=(unsigned)ctx->gpr[27]-0x3a00u;
            @@LOCAL(003,11628,68,b935b5ea31f236ae)@@
            if(start)tp_record(start,20,target,slot,(unsigned)ctx->gpr[30]);
        }
]=])
tp_edit("        return;\n}\n\nvoid func_00070C10(" "        tp_read_scale(unsigned(ctx->lr),ctx->fpr[1]);\n        return;\n}\n\nvoid func_00070C10(")
file(WRITE "${local}" "#include \"${CMAKE_CURRENT_LIST_DIR}/delivery.h\"\n${src}")
get_target_property(units ${PORT_TARGET} SOURCES)
if(NOT "${original}" IN_LIST units)
    message(FATAL_ERROR "Review generated PPU unit for timing scale")
endif()
list(REMOVE_ITEM units "${original}")
set_property(TARGET ${PORT_TARGET} PROPERTY SOURCES "${units};${local}")
set_source_files_properties("${local}" PROPERTIES INCLUDE_DIRECTORIES "${RECOMP_DIR}" COMPILE_OPTIONS "-w")
if(TP_AVX2 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_sources(${PORT_TARGET} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/ppu_fast.cpp")
    get_target_property(ppu_units ${PORT_TARGET} SOURCES)
    foreach(unit IN LISTS ppu_units)
        if(unit MATCHES "/(ppu_recomp_[0-9]+|tp_clock_ppu|tp_flag_ppu)\\.cpp$")
            set_property(SOURCE "${unit}" APPEND PROPERTY COMPILE_OPTIONS "-include;${CMAKE_CURRENT_LIST_DIR}/ppu_fast.h")
        endif()
    endforeach()
endif()
