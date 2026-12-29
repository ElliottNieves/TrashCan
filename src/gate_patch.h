#pragma once
/* Advisory handoff only. The FIFO, not this helper, reads and validates
 * guest commands. A late or missed hint leaves the original timeout in
 * control. One reader owns park/resume and idle entry/exit, multiple SPU
 * producers may publish, and the 0x72420 polling PPU consumes the hints. */
#include <stdint.h>
#include <stdatomic.h>

enum {
    TP_GP_IMAGE=0x664d80u,
    TP_GP_COVERED=1u,
    TP_GP_NOTIFIED=2u,
    TP_GP_MAX_HINTS=16u,
    TP_GP_SPACING=4u
};
typedef struct {
    _Atomic(uint64_t) ticket;
    _Atomic(uint64_t) idle;
    uint32_t sequence;
} tp_gp_state;

typedef struct {
    uint32_t serial,attempts,spacing;
} tp_gp_budget;

static inline uint64_t tp_gp_ticket(uint32_t sequence,uint32_t ea){
    return ((uint64_t)sequence<<32)|ea;
}

/* Low bits are available because a FIFO command is 4-byte aligned. A
 * fresh sequence distinguishes repeated parks at the same jump. */
static inline void tp_gp_park(tp_gp_state *s,uint32_t ea){
    uint64_t ticket=ea && !(ea&3u) ? tp_gp_ticket(++s->sequence,ea) : 0;
    atomic_store_explicit(&s->ticket,ticket,memory_order_release);
}
static inline void tp_gp_resume(tp_gp_state *s){
    atomic_store_explicit(&s->ticket,0,memory_order_release);
}
static inline void tp_gp_enter_idle(tp_gp_state *s){
    uint64_t ticket=atomic_load_explicit(&s->ticket,memory_order_acquire);
    atomic_store_explicit(&s->idle,ticket&~UINT64_C(3),memory_order_release);
}
static inline void tp_gp_leave_idle(tp_gp_state *s){
    atomic_store_explicit(&s->idle,0,memory_order_release);
}

/* Only after the CPU copy that covers the complete parked word. A
 * coincident re-fetch or duplicate transfer can discard the hint. Never
 * spin or exchange any data inside the original DMA or command buffers. */
static inline int tp_gp_cover(tp_gp_state *s,uint32_t image,uint32_t watch,
                               uint32_t ea,uint32_t bytes){
    if(image!=TP_GP_IMAGE || !watch || (watch&3u) || bytes<4 ||
       ea>watch || watch-ea>bytes-4 || bytes-1>UINT32_MAX-ea)return 0;
    uint64_t ticket=atomic_load_explicit(&s->ticket,memory_order_acquire);
    if((uint32_t)ticket!=watch)return 0;
    return atomic_compare_exchange_strong_explicit(&s->ticket,&ticket,ticket|TP_GP_COVERED,
                                                   memory_order_release,memory_order_relaxed);
}

/* Called only at the original 50 us sleep. The first hint can be
 * immediate. Limit later hints to one per four genuine polls and 16 per
 * request. A hint is never eligibility to run the FIFO on this thread. */
static inline uint32_t tp_gp_poll(tp_gp_state *s,tp_gp_budget *b,uint32_t serial,
                                   uint32_t watch){
    if(b->serial!=serial){
        b->serial=serial;b->attempts=0;b->spacing=0;
    }
    if(b->spacing){--b->spacing;return 0;}
    if(!watch || (watch&3u) || b->attempts>=TP_GP_MAX_HINTS)return 0;
    uint64_t ticket=atomic_load_explicit(&s->ticket,memory_order_acquire);
    if((uint32_t)ticket!=(watch|TP_GP_COVERED))return 0;
    const uint64_t waiting=ticket&~UINT64_C(3);
    if(atomic_load_explicit(&s->idle,memory_order_acquire)!=waiting)return 0;
    if(!atomic_compare_exchange_strong_explicit(&s->ticket,&ticket,ticket|TP_GP_NOTIFIED,
                                                 memory_order_acq_rel,memory_order_relaxed))return 0;
    if(atomic_load_explicit(&s->idle,memory_order_acquire)!=waiting)return 0;
    ++b->attempts;
    b->spacing=TP_GP_SPACING-1;
    return watch;
}
