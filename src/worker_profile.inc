// Only for serial 0x664d80. The dispatch clock includes image validation.
// DMA channel timings are nested within execute, so report the difference.
__declspec(thread) LONGLONG tp_phase[6];
__declspec(thread) LONGLONG tp_mfc_time;
void tp_report_worker(u32 a,u32 b) {
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    double k=1000./f.QuadPart/(b-a);
    fprintf(stderr,"[worker] thread=%lu frames=%u..%u lookup=%.3f reset=%.3f image=%.3f input=%.3f execute=%.3f mfc=%.3f finish=%.3f\n",
        GetCurrentThreadId(),a,b,tp_phase[0]*k,tp_phase[1]*k,tp_phase[2]*k,
        tp_phase[3]*k,(tp_phase[4]-tp_mfc_time)*k,tp_mfc_time*k,tp_phase[5]*k);
    memset(tp_phase,0,sizeof(tp_phase));
    tp_mfc_time=0;
}
