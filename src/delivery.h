#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int64_t tp_stamp(void);
void tp_record(int64_t start, unsigned kind, unsigned id, unsigned lr, unsigned value);
extern const unsigned tp_detail_first;
void tp_window(unsigned flip);
void tp_label_wait(void);
void tp_gate_wait(void);
void tp_hint_write(unsigned lane);
void tp_stage_progress(void);
void tp_request_time(unsigned serial);
void tp_latch_time(unsigned serial);
void tp_report_latch(unsigned request);
int tp_at_paired_latch(unsigned request);
void tp_deadline_time(int64_t when);
int tp_tail_wake(void);
int tp_hint_sleep(unsigned lane);
void tp_patch_wait(int entering);
void tp_observe_ppu(void);
void tp_read_scale(unsigned lr,double value);
void tp_count_clock(unsigned kind);
void tp_log_clocks(unsigned request);
#ifdef __cplusplus
}
struct TpCall {
    int64_t start;
    unsigned kind,id,lr,value;
    ~TpCall(){if(start)tp_record(start,kind,id,lr,value);}
};
#endif
