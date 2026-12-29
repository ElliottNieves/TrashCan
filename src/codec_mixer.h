#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grid_math.h"

/* This test-only loop cap lets random counters exercise both the original
 * and specialized arithmetic safely. Live code always uses the guest test. */
#ifdef TP_MIX_LOOP_TEST
static unsigned tp_mix_limit, tp_mix_force;
#define TP_MIX_COND(cond,n) ((n) < tp_mix_limit && (tp_mix_force || (cond)))
#else
#define TP_MIX_COND(cond,n) (cond)
#endif
#include "tp_mixer.inc"
#undef TP_MIX_COND

typedef unsigned (*tp_mix_loop)(spu_context *);
#define TP_MIX_ADDRESS(addr, fast, base) addr,
static const unsigned tp_mix_addresses[] = { TP_MIX_FUNCTIONS(TP_MIX_ADDRESS) };
#undef TP_MIX_ADDRESS
enum { TP_MIX_COUNT = sizeof(tp_mix_addresses) / sizeof(tp_mix_addresses[0]) };

typedef struct {
    unsigned init, disabled, trace, interval, countdown, total;
    unsigned long long counts[TP_MIX_COUNT], checked;
} tp_mixer_options;
static _Thread_local tp_mixer_options tp_mixer;

static void tp_mix_init(tp_mixer_options *opt) {
    const char *check = getenv("TP_CHECK_MIXER_LOOPS");
    opt->interval = check ? (unsigned)atoi(check) : 0;
    opt->countdown = 1;
    opt->trace = !!getenv("TP_COUNT_MIXER_LOOPS");
    opt->disabled = !!getenv("TP_LEGACY_MIXER_LOOPS");
    opt->init = 1;
}

static void tp_run_mix(spu_context *ctx, unsigned id, tp_mix_loop fast, tp_mix_loop base) {
    tp_mixer_options *opt = &tp_mixer;
    if (!opt->init) tp_mix_init(opt);
    unsigned rounds;
    if (opt->disabled || ctx->image_id != 380810790 || g_spu_ls_rdiag ||
        g_spu_ls_wdiag || g_spu_ls_watch_n) {
        rounds = base(ctx);
    } else if (opt->interval && !--opt->countdown) {
        opt->countdown = opt->interval;
        /* A private snapshot for this check, never shared with the game. */
        spu_context *ref = (spu_context *)calloc(1, sizeof(spu_context));
        if (!ref) {
            opt->disabled = 1;
            base(ctx);
            return;
        }
        ref->ls = ref->ls_store;
        memcpy(ref->ls, ctx->ls, SPU_LS_SIZE);
        memcpy(ref->gpr, ctx->gpr, sizeof(ctx->gpr));
        /* An interrupt or a new diagnostic cannot run inside these scoped
         * straight-line loops. Only four-lane operations and LS accesses. */
        unsigned previous = _mm_getcsr();
        unsigned expected = base(ref);
        _mm_setcsr(previous);
        rounds = fast(ctx);
        if (rounds != expected || _mm_getcsr() != previous ||
            memcmp(ctx->gpr, ref->gpr, sizeof(ctx->gpr)) ||
            memcmp(ctx->ls, ref->ls, SPU_LS_SIZE)) {
            _mm_setcsr(previous);
            memcpy(ctx->gpr, ref->gpr, sizeof(ctx->gpr));
            memcpy(ctx->ls, ref->ls, SPU_LS_SIZE);
            rounds = expected;
            opt->disabled = 1;
            fprintf(stderr,"[tp-mix-loop] MISMATCH %04x, restored reference and disabled\n",
                    tp_mix_addresses[id]);
        } else {
            ++opt->checked;
            if (!(opt->checked & (opt->checked-1)))
                fprintf(stderr,"[tp-mix-loop] checked=%llu last=%04x\n",
                        opt->checked, tp_mix_addresses[id]);
        }
        free(ref);
    } else {
        rounds = fast(ctx);
    }
    if (opt->trace) {
        opt->counts[id] += rounds;
        opt->total += rounds;
        if (opt->total >= 65536) {
            opt->total = 0;
            char line[768];
            int pos = 0;
            for (unsigned i=0; i<TP_MIX_COUNT; ++i)
                if (opt->counts[i]) pos += snprintf(line+pos, sizeof(line)-pos, " %04x=%llu",
                    tp_mix_addresses[i], opt->counts[i]);
            fprintf(stderr, "[tp-mix-loop] total iterations%s\n", line);
        }
    }
}
