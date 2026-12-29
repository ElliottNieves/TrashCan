/* Defer only a matched pair of colour transitions between adjacent reads
 * on the same direct list. All resources still enter and leave each list
 * as render targets. The caller is the sole renderer recording thread. */
#ifndef TP_BEFORE_COLOUR_RETURN
#define TP_BEFORE_COLOUR_RETURN() ((void)0)
#endif

static struct {
    int enabled, pending, armed;
    ID3D12GraphicsCommandList *list;
    u32 target, zslot, count, slots[SRV_TABLE_SIZE];
    D3D12_RESOURCE_BARRIER restore[TP_VIEW_LIMIT*SRV_TABLE_SIZE];
    unsigned long long reused, empty, restored, saved;
} tp_colour_hold;

static void tp_colour_hold_begin(void)
{
    memset(&tp_colour_hold, 0, sizeof(tp_colour_hold));
    tp_colour_hold.enabled = tp_batch_colours && !getenv("TP_LEGACY_COLOUR_HOLD");
    fprintf(stderr, "[tp-colour-hold] enabled=%d\n", tp_colour_hold.enabled);
}

static void tp_colour_flush(void)
{
    /* The second pose can have work outstanding even with no colour inputs. */
    TP_BEFORE_COLOUR_RETURN();
    if (!tp_colour_hold.pending) return;
    tp_colour_hold.pending = 0;
    if (tp_colour_hold.count) {
        ID3D12GraphicsCommandList *list = tp_colour_hold.list;
        const UINT n = tp_colour_hold.count * TP_COLOUR_BANKS;
        list->lpVtbl->ResourceBarrier(list, n, tp_colour_hold.restore);
        tp_colour_omitted_calls += n - 1;
        ++tp_colour_hold.restored;
    }
}

static int tp_colour_match(ID3D12GraphicsCommandList *list, u32 target, u32 zslot,
                           const u32 *slots, u32 count)
{
    if (!tp_colour_hold.pending || list != tp_colour_hold.list ||
        target != tp_colour_hold.target || zslot != tp_colour_hold.zslot ||
        count != tp_colour_hold.count) return 0;
    for (u32 k = 0; k < count; ++k) {
        if (slots[k] != tp_colour_hold.slots[k] || slots[k] >= g.n_surfaces)
            return 0;
        const surface_t *s = &g.surfaces[slots[k]];
        if (s->location || s->tex != tp_colour_hold.restore[k*TP_COLOUR_BANKS].Transition.pResource)return 0;
        for(unsigned bank=1;bank<TP_COLOUR_BANKS;bank++)
            if(tp_colour_copy(s->tex,bank)!=tp_colour_hold.restore[k*TP_COLOUR_BANKS+bank].Transition.pResource)
                return 0;
    }
    return 1;
}

/* True means the entire ordered read set already has the required state.
 * A false result always takes the existing transition-to-readable path. */
static int tp_colour_begin(ID3D12GraphicsCommandList *list, u32 target, u32 zslot,
                           u32 mrt, const u32 *slots, u32 count)
{
    tp_colour_hold.armed = 0;
    if (!tp_colour_hold.enabled || !tp_pose_on || !tp_batch_colours ||
        mrt != 1 || target >= g.n_surfaces || g.surfaces[target].location ||
        count > SRV_TABLE_SIZE) {
        tp_colour_flush();
        return 0;
    }
    if (tp_colour_match(list, target, zslot, slots, count)) {
        tp_colour_hold.pending = 0;
        tp_colour_hold.armed = 1;
        if (count) {
            ++tp_colour_hold.reused;
            tp_colour_hold.saved += 2u * TP_COLOUR_BANKS * count;
        } else ++tp_colour_hold.empty;
        return 1;
    }
    if (tp_colour_hold.pending) tp_colour_flush();
    /* Save the exact resource pointers for restoration. A later lookup by
     * slot alone could select a replacement resource following a resize. */
    for (u32 k = 0; k < count; ++k) {
        if (slots[k] == target || slots[k] >= g.n_surfaces) return 0;
        const surface_t *s = &g.surfaces[slots[k]];
        if (s->location || !s->tex) return 0;
        tp_colour_hold.slots[k] = slots[k];
        for (unsigned bank = 0; bank < TP_COLOUR_BANKS; ++bank) {
            D3D12_RESOURCE_BARRIER *b = &tp_colour_hold.restore[k*TP_COLOUR_BANKS+bank];
            b->Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b->Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
            b->Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b->Transition.pResource = bank ? tp_colour_copy(s->tex,bank) : s->tex;
            if(!b->Transition.pResource)return 0;
            b->Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            b->Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        }
    }
    tp_colour_hold.list = list;
    tp_colour_hold.target = target;
    tp_colour_hold.zslot = zslot;
    tp_colour_hold.count = count;
    tp_colour_hold.armed = 1;
    return 0;
}

static int tp_colour_end(void)
{
    if (!tp_colour_hold.armed) {
        tp_colour_flush(); /* before immediate returns, including legacy */
        return 0;
    }
    tp_colour_hold.armed = 0;
    tp_colour_hold.pending = 1;
    return 1;
}

static void tp_colour_raw_barrier(ID3D12GraphicsCommandList *list, UINT n,
                                  const D3D12_RESOURCE_BARRIER *b)
{
    tp_colour_flush();
    list->lpVtbl->ResourceBarrier(list, n, b);
}

/* These wrappers are installed after the pose helpers. Cover operations in
 * included code (e.g. grid upload) as well as in the renderer itself. The
 * draw's own colour transitions bypass them via tp_emit_colour_barriers. */
#define tp_pose_barrier(...) (tp_colour_flush(), tp_pose_barrier(__VA_ARGS__))
#define tp_pose_resource(...) (tp_colour_flush(), tp_pose_resource(__VA_ARGS__))
#define tp_pose_rtv(...) (tp_colour_flush(), tp_pose_rtv(__VA_ARGS__))
#define tp_pose_dsv(...) (tp_colour_flush(), tp_pose_dsv(__VA_ARGS__))
#define tp_pose_clear_color(...) (tp_colour_flush(), tp_pose_clear_color(__VA_ARGS__))
