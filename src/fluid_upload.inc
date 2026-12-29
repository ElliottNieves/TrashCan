#include "fluid_bytes.h"
/* Caller supplies a complete, stable guest grid with 2048-byte row pitch,
 * the original resource and its tracked state. Copy one snapshot into both
 * pose banks, then restore their incoming state. Never flush mid-draw or
 * recycle an upload span until the renderer's normal fence has retired it.
 * Failure leaves the upload cursor, command list and resources untouched. */
static int tp_fluid_upload(ID3D12Resource *tex, const u8 *src,
                           D3D12_RESOURCE_STATES *state)
{
    enum { side = 256, pitch = side * 8, bytes = pitch * side };
    if (!tex || !src || !state || !g.list || !g.upload || !g.upload_mapped)
        return 0;
    D3D12_RESOURCE_DESC rd;
    tex->lpVtbl->GetDesc(tex, &rd);
    if (rd.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D ||
        rd.Format != DXGI_FORMAT_R16G16B16A16_FLOAT || rd.Width != side ||
        rd.Height != side || rd.MipLevels != 1 || rd.DepthOrArraySize != 1 ||
        rd.SampleDesc.Count != 1)
        return 0;

    const u64 start = ((u64)g.upload_used + 511u) & ~(u64)511u;
    if (start + bytes > UPLOAD_SIZE)
        return 0;
    tp_fluid_swap16(g.upload_mapped + start, src, bytes);
    g.upload_used = (u32)(start + bytes);
#if defined(YZ_PERF_PROFILE)
    g_ld_profile.total.texture_upload_bytes += bytes;
#endif
    ld_profile_note_ring_highwater();

    const D3D12_RESOURCE_STATES before = *state;
    D3D12_RESOURCE_BARRIER barrier = {0};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition.pResource = tex;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    if (before != D3D12_RESOURCE_STATE_COPY_DEST) {
        barrier.Transition.StateBefore = before;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        tp_pose_barrier(g.list, 1, &barrier);
    }

    D3D12_TEXTURE_COPY_LOCATION from = {0}, to = {0};
    from.pResource = g.upload;
    from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    from.PlacedFootprint.Offset = start;
    from.PlacedFootprint.Footprint.Format = rd.Format;
    from.PlacedFootprint.Footprint.Width = side;
    from.PlacedFootprint.Footprint.Height = side;
    from.PlacedFootprint.Footprint.Depth = 1;
    from.PlacedFootprint.Footprint.RowPitch = pitch;
    to.pResource = tex;
    to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    to.SubresourceIndex = 0;
    tp_pose_copy_region(g.list, &to, 0, 0, 0, &from, NULL);

    if (before != D3D12_RESOURCE_STATE_COPY_DEST) {
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
        barrier.Transition.StateAfter = before;
        tp_pose_barrier(g.list, 1, &barrier);
    }
    return 1;
}
