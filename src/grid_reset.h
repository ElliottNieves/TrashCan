#pragma once
// Private grid workers clear the low job workspace and the fixed high
// SPURS descriptor block. Only audited generated code can certify the gap.
#define TP_GRID_LOW 0x14000u
// A second band holds the three large advection jobs' DMA and row output.
#define TP_GRID_WIDE 0x28000u
#define TP_GRID_TAIL (SPU_LS_SIZE-0x440u)
// A positive state is an exclusive upper bound on stores below the
// descriptor. Only the generated entry of a checked job enables tracking.
// Round up on first use of a 4 KiB region, never on every vector store.
enum { TP_UNSEEN=0, TP_TRACKED=0x4000, TP_FULL_RESET=-1 };
extern __declspec(thread) int tp_grid_state;

static inline void tp_grid_mark(uint32_t address) {
    uint32_t aligned=address & 0x3fff0u;
    // TP_FULL_RESET casts above every address. A subsequent low write
    // can never bring an invalidated job back onto the reuse path.
    if(aligned>=(unsigned)tp_grid_state && aligned<TP_GRID_TAIL && tp_grid_state!=TP_UNSEEN){
        tp_grid_state=aligned>=TP_GRID_WIDE ? TP_FULL_RESET : (int)((aligned+4096u)&~4095u);
    }
}
static inline void tp_grid_dma(uint32_t cmd) {
    // All commands except direct outgoing PUTs conservatively invalidate.
    if(cmd!=MFC_PUT_CMD && cmd!=MFC_PUTB_CMD && cmd!=MFC_PUTF_CMD)
        tp_grid_state=TP_FULL_RESET;
}
