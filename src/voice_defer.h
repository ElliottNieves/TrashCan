#pragma once
// Included only by the local copy of PPU unit 003. A pending entry is an
// uncompleted *wait*, never a queued stop request or a substitute voice.
#include <atomic>
#include <chrono>
#include <thread>

extern "C" unsigned cellGcm_flip_request_count();
static void tp_voice_wait_loop(ppu_context*, bool);
namespace tp_voice {
using Clock = std::chrono::steady_clock;
static const bool audit = getenv("TP_VOICE_AUDIT") != nullptr;
static const bool enabled = getenv("TP_POSE60") && !getenv("TP_LEGACY_VOICE_WAIT")
                         && !getenv("TP_TRACE_VOICE");
static constexpr unsigned all = 256;
static constexpr unsigned capacity = 6;
struct Pending {
    ppu_context saved;
    unsigned id, flag, caller, request;
    bool crossed_flip;
    Clock::time_point started;
};
struct State {
    Pending items[capacity];
    unsigned count;
    ppu_context* owner;
    bool joining;
};
static thread_local State state{};

// The guest clears +8 BEFORE releasing the sample handle at +12. Cover that
// small interval, including the callback table scan, before reusing a slot.
static std::atomic<unsigned> releasing[all]{};
struct Callback {
    unsigned id = all;
    void begin(unsigned voice) {
        if (voice < all && enabled) {
            id = voice;
            releasing[id].fetch_add(1);
        }
    }
    ~Callback() {
        if (id < all) releasing[id].fetch_sub(1, std::memory_order_release);
    }
};

static bool detached(const ppu_context* ctx) {
    if (ctx != state.owner || state.joining || ctx->gpr[3] >= all ||
        ctx->gpr[4] || ctx->gpr[5]) return false;
    // US 01.00. Only these actor calls discard the result and no longer
    // require the old handle. All other callers wait in the original place.
    switch (ctx->lr) {
        // The fall transition at 14e420 can also stop the separate
        // +0x30fc voice in 0xc4d58 before starting its next sound.
        case 0x14e420: case 0x14e56c: case 0xc4de0:
        case 0x7fe14: case 0x7fed4: case 0x965ec:
        case 0x801dc: case 0x8044c: case 0x806b8:
        // These branches replace the actor's +0xc0 field with -1.
        case 0x1492c0: case 0x14937c: case 0x14944c: case 0x1494a0:
        case 0x1494f4: case 0x14b340: case 0x14b398:
            return true;
        default: return false;
    }
}

static bool suspend(ppu_context* ctx) {
    auto& s = state;
    if (s.count == capacity || ctx->gpr[31] || ctx->gpr[28] ||
        ctx->gpr[30] >= all || ctx->gpr[25] != ctx->gpr[27]) return false;
    PPU_MM_SNAP
    const auto manager = vm_read32(ctx->gpr[27]);
    const unsigned id = unsigned(ctx->gpr[30]);
    if (!manager || ctx->gpr[9] != manager + 0x100u + 32u * id) return false;
    // The stop code has already deregistered every matching handler.
    for (unsigned i=0; i<4; ++i)
        if (vm_read32(manager + 0x2684u + 12u*i) == id) return false;
    auto& p = s.items[s.count++];
    p.saved = *ctx;
    p.id = id;
    p.crossed_flip = false;
    p.flag = unsigned(ctx->gpr[9]) + 8;
    if (audit) {
        p.caller = unsigned(vm_read64(ctx->gpr[1]+0xc0));
        p.request = cellGcm_flip_request_count();
        p.started = Clock::now();
    }
    return true;
}

// The bulk volume walk would see the detached voice inactive after the
// synchronous wait. Follow that same branch for the exact pending record.
// Keep the real active byte, handle and all other channels untouched.
static bool skip_fade(ppu_context* ctx, unsigned id, unsigned flag) {
    if (ctx != state.owner) return false;
    for (unsigned i=0; i<state.count; ++i) {
        const auto& p = state.items[i];
        if (p.id == id && p.flag == flag) return true;
    }
    return false;
}

// Use a fresh guest stack frame below the current stack, never the original
// actor's expired frame. Only resume the poll and its genuine timeout path.
// The waiting code has no stack locals and calls the same guest syscalls.
static void finish(ppu_context* ctx, unsigned where, unsigned id=all) {
    auto& s = state;
    if (!s.count || s.joining || ctx != s.owner) return;
    PPU_MM_SNAP
    s.joining = true;
    for (unsigned i=0; i<s.count;) {
        auto& p = s.items[i];
        if (id != all && p.id != id) { ++i; continue; }
        const auto start = audit ? Clock::now() : Clock::time_point{};
        const unsigned manager = vm_read32(p.saved.gpr[27]);
        const bool same = manager && manager + 0x108u + 32u*p.id == p.flag;
        const bool busy = same && vm_read8(p.flag);
        // A flip doesn't consume audio state. Reap completed releases now.
        // An outstanding callback may span one flip only. Actual consumers
        // and shutdown still join immediately, regardless of frame age.
        if (busy && where == 0x72348 && !p.crossed_flip) {
            p.crossed_flip = true;
            ++i;
            continue;
        }
        if (busy) {
            p.saved.gpr[1] = ctx->gpr[1] - 0xb0;
            tp_voice_wait_loop(&p.saved, false);
        }
        while (releasing[p.id].load(std::memory_order_acquire))
            std::this_thread::yield();
        if (audit) {
            const auto end = Clock::now();
            fprintf(stderr, "[tp-voice] request=%u caller=%x voice=%u fence=%x same=%d busy=%d polls=%u overlap_us=%lld wait_us=%lld\n",
                    p.request, p.caller, p.id, where, int(same), int(busy), unsigned(p.saved.gpr[31]),
                    (long long)std::chrono::duration_cast<std::chrono::microseconds>(start-p.started).count(),
                    (long long)std::chrono::duration_cast<std::chrono::microseconds>(end-start).count());
        }
        if (i != --s.count) p = s.items[s.count];
    }
    s.joining = false;
}

static void boundary(ppu_context* ctx) {
    if (!enabled) return;
    finish(ctx, 0x72348);
    if (!state.count) state.owner = ctx;
}

static bool before_stop(ppu_context* ctx) {
    const bool can_defer = detached(ctx);
    if (state.count) finish(ctx, 0x6ad88, can_defer ? unsigned(ctx->gpr[3]) : all);
    return can_defer;
}

// 0x175258 chooses the first free MultiStream channel. Leave its mutex,
// reservation and error handling untouched. If the table is full or a
// released channel is next, complete pending waits before allocation.
// Recheck the actual choice after the locked call in case it changed.
static void before_alloc(ppu_context* ctx) {
    if (!state.count || ctx != state.owner) return;
    PPU_MM_SNAP
    const unsigned n = vm_read32(vm_read32(ctx->gpr[2]-0x12a4));
    const unsigned base = vm_read32(vm_read32(ctx->gpr[2]-0x12c0));
    if (base && n <= all) {
        for (unsigned i=0; i<n; ++i) {
            if (vm_read8(base + 0x490u*i + 0x23)) continue;
            finish(ctx, 0x6ba8c, i);
            return;
        }
    }
    finish(ctx, 0x6ba8c);
}
} // namespace tp_voice
