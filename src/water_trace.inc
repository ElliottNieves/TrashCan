/* TP_WATER_TRACE=1: sample the two guest water meshes. =2 also retains
 * a few paired RGBA crops. This PSO consumes colour/normal attributes,
 * not the three SPU fire/smoke grids. The texture slot is often stale.
 * Record original-pose draws only, and use the normal completed fence
 * for readback, with no extra batch, flush or simulation-visible change. */
#include "water_pixels.h"
#include "water_motion.h"
#include "water_snapshot.h"
#include "water_billboard.h"
#include "water_camera.h"
#include "water_particles.h"
#include "oil_motion.h"
static unsigned tp_oil_surface_mode,tp_oil_surface_trace,tp_oil_camera_active,tp_oil_camera_frame[2];
static tp_water_vertex tp_oil_check_vertices[TP_WATER_TOP_N];
static tp_oil_surface_tag tp_oil_surface_source;
extern int tp_water_acquire(unsigned request,tp_water_snapshot *copy,tp_water_snapshot *oil);
extern int tp_water_acquire_drops(unsigned request,tp_drop_frame *copy);
static tp_drop_frame tp_drop_cache;
static int tp_drop_group;
static u32 tp_drop_epoch;
enum { TP_WATER_X = 240, TP_WATER_Y = 192, TP_WATER_SIDE = 320 };
static struct {
    ID3D12Resource *readback;
    unsigned mode, pending, scale, frame, bytes, snapshot, points, drop_motion, drop_clock, oil_points;
} tp_water_trace;

static void tp_water_trace_init(void) {
    const char *v = getenv("TP_WATER_TRACE");
    tp_water_trace.mode = v && !strcmp(v,"2") ? 2 : v && !strcmp(v,"1");
    v = getenv("TP_WATER_SNAPSHOT");
    tp_water_trace.snapshot = tp_water_use_snapshot(v,getenv("TP_POSE60")!=NULL,getenv("TP_POSE_IDENTITY")!=NULL);
    v = getenv("TP_WATER_POINTS");
    tp_water_trace.points = !v || !strcmp(v,"1");
    v = getenv("TP_WATER_SNAPSHOT");
    tp_water_trace.drop_clock = tp_water_trace.points && (!v || !strcmp(v,"1"));
    v = getenv("TP_WATER_MOTION");
    tp_water_trace.drop_motion = tp_water_trace.drop_clock && (!v || strcmp(v,"0"));
    v = getenv("TP_OIL_POINTS");
    tp_water_trace.oil_points = tp_water_trace.drop_clock && v && !strcmp(v,"1");
    unsigned flags=tp_water_trace.snapshot?tp_oil_surface_flags():0;
    tp_oil_surface_trace=(flags&2)!=0;
    tp_oil_surface_mode=(flags&1)?1:flags;
    v=getenv("TP_SURFACE_CAMERA");
    tp_oil_camera_active=v && !strcmp(v,"1");
}
static void tp_water_trace_close(void) {
    if (tp_water_trace.readback)
        tp_water_trace.readback->lpVtbl->Release(tp_water_trace.readback);
    memset(&tp_water_trace,0,sizeof(tp_water_trace));
}
static int tp_water_trace_open(unsigned scale) {
    if (tp_water_trace.readback) return scale == tp_water_trace.scale;
    if (!scale || scale > 4) return 0;
    tp_water_trace.scale = scale;
    tp_water_trace.bytes = TP_WATER_SIDE * TP_WATER_SIDE * 4 * scale * scale;
    D3D12_HEAP_PROPERTIES heap = {0};
    heap.Type = D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC desc = {0};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = 4 * tp_water_trace.bytes;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev,&heap,D3D12_HEAP_FLAG_NONE,
            &desc,D3D12_RESOURCE_STATE_COPY_DEST,NULL,&IID_ID3D12Resource,
            (void**)&tp_water_trace.readback))) {
        fprintf(stderr,"[tp-water-trace] no readback buffer\n");
        tp_water_trace.mode = 0;
        return 0;
    }
    return 1;
}
static void tp_water_capture(ID3D12Resource *scene, unsigned slot) {
    const u32 scale = tp_water_trace.scale;
    D3D12_RESOURCE_BARRIER bar = {0};
    bar.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    bar.Transition.pResource = scene;
    bar.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    g.list->lpVtbl->ResourceBarrier(g.list,1,&bar);
    D3D12_TEXTURE_COPY_LOCATION src = {0}, dst = {0};
    src.pResource = scene;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.pResource = tp_water_trace.readback;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint.Offset = slot * tp_water_trace.bytes;
    D3D12_SUBRESOURCE_FOOTPRINT *fp = &dst.PlacedFootprint.Footprint;
    fp->Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    fp->Width = fp->Height = TP_WATER_SIDE * scale;
    fp->Depth = 1;
    fp->RowPitch = fp->Width * 4;
    D3D12_BOX box = {TP_WATER_X*scale,TP_WATER_Y*scale,0,
        (TP_WATER_X+TP_WATER_SIDE)*scale,(TP_WATER_Y+TP_WATER_SIDE)*scale,1};
    g.list->lpVtbl->CopyTextureRegion(g.list,&dst,0,0,0,&src,&box);
    bar.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
    bar.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    g.list->lpVtbl->ResourceBarrier(g.list,1,&bar);
}
static const char *tp_water_part(unsigned part) { return part ? "front" : "surface"; }

static int tp_water_trace_begin(u32 target, u32 index_count, u32 vertices,
                                u32 stride, const void *data) {
    if (g_ld_frames < 1440 || g_ld_frames > 3240 || stride != 48 || !data ||
        !((index_count == 4800 && vertices == 867) || (index_count == 300 && vertices == 102)) ||
        live_legacy_pso_key() != 0xb6b42c4846e5cf0eull) return -1;
    surface_t *scene = &g.surfaces[target];
    int part = index_count == 300;
    tp_water_vertex marker;
    memcpy(&marker,(const u8*)data+(vertices/2)*stride,sizeof(marker));
    if (!tp_water_marker(marker,vertices)) return -1;
    if (tp_water_trace.mode == 2) {
        /* Fetch order is the first-use order of the triangle list.
         * Compare the two rim corners and centre with tp_water_generated. */
        LARGE_INTEGER stamp;
        QueryPerformanceCounter(&stamp);
        u32 y[3];
        const u8 *src=(const u8 *)data;
        memcpy(y,src+(part?2:0)*stride+4,4);
        memcpy(y+1,src+(vertices/2)*stride+4,4);
        memcpy(y+2,src+(part?101:100)*stride+4,4);
        fprintf(stderr,"[tp-water-fetch] frame=%u flip=%u ticks=%lld part=%s y=%08x,%08x,%08x\n",
                g_ld_frames,cellGcm_flip_request_count(),stamp.QuadPart,tp_water_part(part),y[0],y[1],y[2]);
    }
    if (g_ld_frames % 20 && g_ld_frames != 1770) return -1;
    if (tp_water_trace.pending & (1u << part)) return -1;
    if (!scene->tex || scene->fmt != DXGI_FORMAT_R8G8B8A8_UNORM ||
        scene->w != 960 || scene->h != 540 || !tp_water_trace_open(tp_scale)) {
        fprintf(stderr,"[tp-water-trace] unsupported scene frame=%u %ux%u format=%u\n",
                g_ld_frames,scene->w,scene->h,(unsigned)scene->fmt);
        return -1;
    }
    float lo = 1e20f, hi = -1e20f, amin = 1e20f, amax = -1e20f;
    float middle[12];
    for (u32 i = 0; i < vertices; ++i) {
        float v[12];
        memcpy(v,(const u8*)data + stride*i,sizeof(v));
        if (v[1] < lo) lo = v[1];
        if (v[1] > hi) hi = v[1];
        if (v[11] < amin) amin = v[11];
        if (v[11] > amax) amax = v[11];
        if (i == vertices/2) memcpy(middle,v,sizeof(v));
    }
    render_state_t rs;
    decode_render_state(&rs);
    fprintf(stderr,"[tp-water-draw] frame=%u part=%s y=%.5g,%.5g a=%.4g,%.4g center=%.4g,%.4g,%.4g normal=%.4g,%.4g,%.4g rgba=%.4g,%.4g,%.4g,%.4g scene=%08x blend=%u:%x/%x depth=%u:%x write=%u mask=%x\n",
            g_ld_frames,tp_water_part(part),lo,hi,amin,amax,middle[0],middle[1],middle[2],
            middle[4],middle[5],middle[6],middle[8],middle[9],middle[10],middle[11],
            scene->offset,rs.blend_enable,rs.sf_rgb,rs.df_rgb,rs.depth_test,rs.depth_func,
            rs.depth_write,rs.color_mask);
    tp_water_trace.frame = g_ld_frames;
    tp_water_capture(scene->tex,2u*part);
    return part;
}
static void tp_water_trace_end(u32 target,unsigned part) {
    tp_water_capture(g.surfaces[target].tex,2*part+1);
    tp_water_trace.pending |= 1u << part;
}
static void tp_water_trace_finish(void) {
    const unsigned mask = tp_water_trace.pending, frame = tp_water_trace.frame;
    tp_water_trace.pending = 0;
    u8 *mapped = NULL;
    if (FAILED(tp_water_trace.readback->lpVtbl->Map(tp_water_trace.readback,0,NULL,(void**)&mapped))) {
        fprintf(stderr,"[tp-water-trace] map failed frame=%u\n",frame);
        return;
    }
    const unsigned s = tp_water_trace.scale, side = TP_WATER_SIDE * s;
    for (unsigned part = 0; part < 2; ++part) if (mask & (1u << part)) {
        const u8 *a = mapped + 2*part*tp_water_trace.bytes;
        tp_water_pixels p = tp_water_compare(a,a + tp_water_trace.bytes,side,side,4*side);
        fprintf(stderr,"[tp-water-pixels] frame=%u part=%s scale=%u rgb=%u strong=%u alpha=%u peak=%u bounds=%u,%u,%u,%u sums=%lld,%lld,%lld\n",
                frame,tp_water_part(part),s,p.visible,p.strong,p.alpha,p.max_rgb,
                TP_WATER_X+p.xmin/s,TP_WATER_Y+p.ymin/s,TP_WATER_X+p.xmax/s,TP_WATER_Y+p.ymax/s,
                (long long)p.rgb[0],(long long)p.rgb[1],(long long)p.rgb[2]);
        if (tp_water_trace.mode == 2 && (frame == 1600 || frame == 1770 || frame == 1860 ||
                                         frame == 2200 || frame == 2600 || frame == 2800)) {
            char path[80];
            snprintf(path,sizeof(path),"water-%u-%s-%u.rgba",frame,tp_water_part(part),side);
            FILE *f = fopen(path,"wb");
            if (f) { fwrite(a,tp_water_trace.bytes,2,f); fclose(f); }
        }
    }
    D3D12_RANGE nowrites = {0,0};
    tp_water_trace.readback->lpVtbl->Unmap(tp_water_trace.readback,0,&nowrites);
}
