# Include from fast.cmake after optional ACK changes, immediately BEFORE
# file(WRITE ".../tp_channels.c" ...). Consumes and returns channels in src.
# Preserve the original spu_coherency.c as a dependency and change only the
# two LR wake calls in its private copy. The shared marker lives in channels.
function(hk_atomic_review first last digest)
    string(FIND "${src}" "${first}" at)
    if(at LESS 0)
        message(FATAL_ERROR "Missing GETLLAR fixture anchor ${first}")
    endif()
    string(SUBSTRING "${src}" ${at} -1 tail)
    string(FIND "${tail}" "${last}" size)
    if(size LESS 1)
        message(FATAL_ERROR "Missing GETLLAR fixture anchor ${last}")
    endif()
    string(SUBSTRING "${tail}" 0 ${size} block)
    string(SHA256 hash "${block}")
    if(NOT hash STREQUAL digest)
        message(FATAL_ERROR "Review changed GETLLAR or wake ordering at ${first}")
    endif()
    set(hk_atomic_block "${block}" PARENT_SCOPE)
endfunction()

function(hk_atomic_hook)
    file(READ "${spudir}/spu_context.h" layout)
    string(REPLACE "\r\n" "\n" layout "${layout}")
    string(SHA256 digest "${layout}")
    if(NOT digest STREQUAL "1a4f91eebc3b3d61c61f01b312d07d0be79ac5acb4560d2023e4d8307453a367")
        message(FATAL_ERROR "Review SPU context layout and interlocked LR publication")
    endif()
    string(REPLACE "\r\n" "\n" src "${src}")
    string(REGEX MATCHALL "&ctx->ch_wait_cv" references "${src}")
    list(LENGTH references count)
    if(NOT count EQUAL 2)
        message(FATAL_ERROR "Review new channel waits or wakes")
    endif()
    hk_atomic_review("static int spu_mfc_atomic(" "static int channel_is_mfc("
        "26e6d8e109f264b60e49e674e53a985c5f54fc9530bbfef1fea8e330546e5d6b")
    hk_atomic_review("static void spu_resv_lost_poll(" "/* ====================================="
        "dd2afceae15761fbd3f543fb820b68fd13690c77355fb73bf115dca5c80f456a")
    hk_atomic_review("        memcpy(ls, mem, MFC_ATOMIC_LINE);" "        /* MFC_RdAtomicStat after"
        "456f823b7b22fe1e5aa4aedab19424f495a9c081dc17801b77cd77e56506de12")
    tp_edit("static int spu_mfc_atomic("
        "#include \"${CMAKE_CURRENT_LIST_DIR}/hk_atomic_copy.h\"\nstatic int spu_mfc_atomic(")
    tp_edit("        yz_lockstep_tick(ctx);"
        "        yz_lockstep_tick(ctx);\n        const int hk_single_read=hk_atomic_enabled(ctx);")
    tp_edit("${hk_atomic_block}" [=[        if (hk_single_read) {
            hk_atomic_copy(ls, ctx->resv_line, mem);
        } else {
            memcpy(ls, mem, MFC_ATOMIC_LINE);
            memcpy(ctx->resv_line, ls, MFC_ATOMIC_LINE);
        }
]=])
    tp_edit("    ctx->status = SPU_STATUS_WAITING_CHANNEL;"
        "    hk_atomic_arm_wait();\n    ctx->status = SPU_STATUS_WAITING_CHANNEL;")
    set(src "${src}" PARENT_SCOPE)

    file(READ "${spudir}/spu_coherency.c" src)
    string(REPLACE "\r\n" "\n" src "${src}")
    string(SHA256 digest "${src}")
    if(NOT digest STREQUAL "ea2346e1007ec0e56fd6395a6970e94b9e0cc82f378e425d2177fd7f0ea385bf")
        message(FATAL_ERROR "Review changed reservation and notification semantics")
    endif()
    tp_edit("#include \"spu_coherency.h\""
        "#include \"spu_coherency.h\"\nvoid hk_atomic_line_wake(spu_context *ctx);")
    tp_edit("spu_ch_wake(c);" "hk_atomic_line_wake(c);")
    # MinGW's upstream test-and-set loop can occupy every available core
    # while the thread owning the reservation lock is descheduled. Keep
    # the same exclusive critical sections for both PPU and SPU callers.
    tp_edit("#elif defined(_WIN32)" [=[#elif defined(_WIN32) && defined(__MINGW32__)
#include <windows.h>
static SRWLOCK g_lockline = SRWLOCK_INIT;
void spu_lockline_lock(void)   { AcquireSRWLockExclusive(&g_lockline); }
void spu_lockline_unlock(void) { ReleaseSRWLockExclusive(&g_lockline); }
#elif defined(_WIN32)]=])
    set(local_coh "${CMAKE_CURRENT_BINARY_DIR}/tp_hk_coherence.c")
    file(WRITE "${local_coh}" "${src}")
    tp_variant("${spudir}/spu_coherency.c" "${local_coh}" "${spudir}")
endfunction()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${spudir}/spu_context.h")
hk_atomic_hook()
