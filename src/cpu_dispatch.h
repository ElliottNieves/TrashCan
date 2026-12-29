#pragma once
#define TP_CPU_DISPATCH 1
// Baseline code only. Set once before guest startup, before any worker begins.
#ifdef __cplusplus
extern "C" {
#endif
extern int tp_fast_cpu;
void tp_select_cpu(void);
#ifdef __cplusplus
}
#endif
