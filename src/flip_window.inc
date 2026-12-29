/* The ticker still issues one VBlank and one conditional flip per clock.
 * Before the second blank a valid colour pair may already be on the way to
 * the display FIFO. Service the real RSX until the actual request arrives,
 * never consume a marker, manufacture a request or bypass the field fence. */
#include "flip_window.h"
extern "C" int tp_existing_flip();
extern "C" int tp_pose_active();
extern "C" void tp_fifo_drain();
extern "C" void tp_fifo_wait(unsigned);
namespace {
thread_local tp_flip_window window{};
thread_local unsigned pairedLatch=0;
const bool retryPair=std::getenv("TP_RETRY_PAIR")!=nullptr;
const bool useWindow=std::getenv("TP_LATE_LATCH")!=nullptr;
const int menuHz=[](){
    auto s=std::getenv("TP_MENU_HZ");
    if(!s)return 0;
    const int requested=std::atoi(s);
    return requested==30 || requested==60 ? requested:0;
}();
const bool logMenu=std::getenv("TP_TRACE_MENU")!=nullptr;
thread_local unsigned roomId;
}
// Both publish and TickFlip run on the RSX owner. No reads of guest
// memory or writes to guest flags. Stop as soon as the room disappears.
extern "C" int tp_menu_publish(unsigned id,int room){
    if(logMenu && (room || roomId))
        std::fprintf(stderr,"[tp-room] %u %d %u %u %lld %lld\n",id,room,pairedLatch,
                     window.ticks,completion.due,now());
    roomId=room?id:0;
    return room?menuHz:0;
}
static bool menuInterval(){
    return roomId && (roomId==pairedLatch || roomId==pairedLatch+1);
}
extern "C" int tp_menu_hold(){
    return menuHz==30 && menuInterval() && window.ticks==1;
}
// Most snapshots are published one tick before the flip latches. A late
// snapshot can be published at the latch itself. Normalize both to the
// previous tick for the display FIFO after a sustained two-tick cadence.
extern "C" int tp_at_paired_latch(unsigned request){
    return useWindow && request && pairedLatch==request &&
           window.ticks==0 && window.pairs==4;
}
extern "C" void tp_stage_progress(){
    window.progress=1;
}
extern "C" void tp_serve_flip(){
    bool room=menuInterval() && ((menuHz==60 && window.ticks==1) ||
                                (menuHz==30 && window.ticks==2));
    const bool followup=retryPair && tp_window_followup(&window);
    if(!useWindow || (!room && !followup && !tp_window_eligible(&window) && !(retryPair && tp_window_retry(&window))) ||
       !tp_pose_active() || tp_existing_flip())return;
    static const int64_t hz=[](){
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f.QuadPart;
    }();
    const int64_t start=now();
    unsigned retries=0;
    while(tp_window_remaining(completion.due,now(),hz,followup)>0){
        if(tp_existing_flip())break;
        tp_fifo_drain();
        ++retries;
        if(tp_existing_flip())break;
        const auto left=tp_window_remaining(completion.due,now(),hz,followup);
        if(left<=0)break;
        tp_fifo_wait(1);
    }
    if(retries && !followup)window.attempted=1;
    if(trackDeadline && retries)
        std::fprintf(stderr,"[tp-window] due=%lld start=%lld end=%lld drains=%u ready=%d\n",
                     completion.due,start,now(),retries,tp_existing_flip());
}
