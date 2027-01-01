#pragma once

// Only the first list after presentation can be shortened. A screen
// with 96..159 draws normally submits nothing until its reference fence.
// Learn from the preceding reference, never from the small present pass.
// Keep explicit chunk sizes and early submits at parked commands separate.
enum { TP_CHUNK_SHORT=96, TP_CHUNK_NORMAL=160 };
typedef struct {
    unsigned limit;
    int adaptive, short_next, short_active;
} tp_chunk_plan;

static inline void tp_chunk_finish(tp_chunk_plan *plan, int reference, int present,
                                   unsigned submitted, unsigned remaining) {
    if(!plan->adaptive)return;
    if(reference) {
        // After one short list all further lists are full size. Two
        // submitted lists therefore already exceed the learning window.
        plan->short_next=(!submitted && remaining>=TP_CHUNK_SHORT && remaining<TP_CHUNK_NORMAL) ||
            (submitted==1 && plan->short_active && remaining<TP_CHUNK_NORMAL-TP_CHUNK_SHORT);
    }
    plan->short_active=present && plan->short_next;
    plan->limit=plan->short_active?TP_CHUNK_SHORT:TP_CHUNK_NORMAL;
}
