#pragma once
#include "grid_reset.h"
static inline void tp_checked_write(spu_context *ctx,uint32_t a,u128 value) {
    tp_grid_mark(a);
    spu_ls_write128(ctx,a,value);
}
static inline void tp_checked_store(uint8_t *ls,uint32_t a,u128 value) {
    tp_grid_mark(a);
    tp_store(ls,a,value);
}
static inline void tp_checked_cmd(spu_context *ctx,u128 value) {
    tp_grid_dma(value._u32[0]);
    spu_wrch(ctx,MFC_Cmd,value);
}
