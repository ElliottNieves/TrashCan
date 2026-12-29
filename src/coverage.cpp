#include "port_extension.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <windows.h>

extern "C" int ps3_hle_has(uint32_t nid);
extern "C" unsigned cellGcm_flip_request_count();

#include "work_marks.h"
static WorkMarks tp_work_marks;
extern "C" void tp_work_arm(unsigned r,unsigned draws){
    unsigned slot=tp_work_marks.arm(r,draws);
    if(slot)std::fprintf(stderr,"[tp-work] slot=%u start=%u draws=%u\n",slot,r+1,draws);
}
extern "C" unsigned tp_work_read(unsigned r,unsigned* base){
    return tp_work_marks.read(r,base);
}
void ps3_sampler_start();
extern "C" void ppu_report_guest_lrs();
void tp_report_fence();
void tp_init_semaphores();
void tp_input_start();
void tp_input_stop();
void tp_font_start();
void tp_input_poll();
void tp_enable_edge();
void tp_enable_resc_probe();
void tp_enable_recording_query();
namespace {
void prepare(const char*) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
}
void start(const char*) {
    // Observe real registrations, including the context-specific FS and CRT handlers.
    // The default mode evaluates imports only, before game code gets control.
    const char* run = std::getenv("TP_PROBE_BOOT");
    if (run && std::strcmp(run,"1")==0) {
        if (!std::getenv("TP_ZERO_LABELS")) tp_init_semaphores();
        if (std::getenv("TP_EDGE_TEST")) tp_enable_edge();
        // A scripted startup test may use the live splash setting with
        // a hidden window. Its focus-loss handler would erase libpad input.
        const bool replay=std::getenv("TP_GRID_BENCH") && std::getenv("TP_REPLAY_PAD");
        const bool scripted=std::getenv("PAD_SCRIPT") || std::getenv("PAD_FILE");
        if (replay || (std::getenv("TP_INTERACTIVE") && !scripted)) tp_input_start();
        if (std::getenv("TP_FONT")) tp_font_start();
        ps3_sampler_start();
        if (std::getenv("TP_RESC_TEST")) tp_enable_resc_probe();
        if (std::getenv("TP_REC_TEST")) tp_enable_recording_query();
        return;
    }
    FILE* list = std::fopen("nids.txt","r");
    if (!list) { std::fprintf(stderr,"Expected nids.txt in the probe directory.\n"); std::exit(2); }
    unsigned nid = 0, total = 0, present = 0;
    while (std::fscanf(list,"%x",&nid)==1) {
        int found = ps3_hle_has(nid);
        std::printf("[import] %08X %d\n",nid,found);
        ++total;
        present += found != 0;
    }
    const bool valid = std::feof(list) && total > 0;
    std::fclose(list);
    std::printf("[coverage] %u of %u registered\n",present,total);
    std::exit(valid ? 0 : 2);
}
void frame() {
    tp_input_poll();
    static ULONGLONG next = GetTickCount64()+2000;
    static unsigned reports = 0;
    if (reports<4 && GetTickCount64()>=next && std::getenv("PS3_SAMPLE")) {
        tp_report_fence();
        ppu_report_guest_lrs();
        next += 2000;
        ++reports;
    }
    static unsigned prior = 0;
    unsigned count = cellGcm_flip_request_count();
    if (count != prior && (count <= 3 || count / 60 > prior / 60))
        std::fprintf(stderr,"[probe] guest flips %u\n",count);
    prior = count;
}
struct Setup {
    Setup() {
        const PortExtensionCallbacks callbacks{prepare,start,frame,tp_input_stop};
        if (port_extension_register(&callbacks) != 0) std::abort();
    }
} setup;
}
