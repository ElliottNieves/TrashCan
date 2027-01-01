/* A manual spread is two 64 MiB RGBA images. Record one 4 MiB copy in a
 * light frame, or two before the title on an otherwise empty list.
 * Keep the texture private in COPY_DEST until all
 * rows have been copied. An early turn takes the ordinary upload path.
 * All state here belongs to the renderer, never the decompression worker. */
#include "menu_residency.h"
enum { TP_PAGE_ROWS=4096, TP_PAGE_STRIP=256, TP_PAGE_PITCH=4096*4 };
typedef struct {
    ID3D12Resource *tex;
    u32 row,started,retry;
    char id[65];
} tp_page_transfer;
/* Reuse the two startup slots for the manual after the title transition,
 * then for the Game Over image once the gameplay HUD has appeared.
 * The third slot serves one forward read. Before the manual is open it
 * can hold the main menu atlas without allocating another page. */
static tp_page_transfer tp_pages[3];

static void tp_page_close(void){
    for(int i=0;i<3;i++){
        ID3D12Resource *tex=tp_pages[i].tex;
        if(tex)tex->lpVtbl->Release(tex);
    }
    memset(tp_pages,0,sizeof(tp_pages));
}

static ID3D12Resource *tp_page_consume(const char *id){
    for(int i=0;i<3;i++){
        tp_page_transfer *p=&tp_pages[i];
        if(!p->tex || p->row!=TP_PAGE_ROWS || memcmp(id,p->id,65))continue;
        ID3D12Resource *tex=p->tex;
        if(tp_art.timing)fprintf(stderr,"[tp-page-use] frame=%u id=%.12s\n",g_ld_frames,id);
        memset(p,0,sizeof(*p));
        return tex;
    }
    return NULL;
}

static int tp_page_begin(tp_page_transfer *p,const char *id){
    if(!tp_menu_upload_budget())return 0;
    D3D12_HEAP_PROPERTIES heap={0};
    heap.Type=D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc={0};
    desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width=desc.Height=TP_PAGE_ROWS;
    desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    if(FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev,&heap,D3D12_HEAP_FLAG_NONE,
        &desc,D3D12_RESOURCE_STATE_COPY_DEST,NULL,&IID_ID3D12Resource,(void**)&p->tex)))return 0;
    memcpy(p->id,id,65);
    p->started=g_ld_frames;
    return 1;
}

static void tp_page_copy(tp_page_transfer *p,const u8 *pixels,u32 start){
    const u32 bytes=TP_PAGE_STRIP*TP_PAGE_PITCH;
    memcpy(g.upload_mapped+start,pixels+p->row*TP_PAGE_PITCH,bytes);
    D3D12_TEXTURE_COPY_LOCATION src={0},dst={0};
    src.pResource=g.upload;
    src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    src.PlacedFootprint.Offset=start;
    src.PlacedFootprint.Footprint.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    src.PlacedFootprint.Footprint.Width=TP_PAGE_ROWS;
    src.PlacedFootprint.Footprint.Height=TP_PAGE_STRIP;
    src.PlacedFootprint.Footprint.Depth=1;
    src.PlacedFootprint.Footprint.RowPitch=TP_PAGE_PITCH;
    dst.pResource=p->tex;
    dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    g.list->lpVtbl->CopyTextureRegion(g.list,&dst,0,p->row,0,&src,NULL);
    g.upload_used=start+bytes;
    ld_profile_note_ring_highwater();
#if defined(YZ_PERF_PROFILE)
    g_ld_profile.total.texture_upload_bytes+=bytes;
#endif
    p->row+=TP_PAGE_STRIP;
    if(p->row==TP_PAGE_ROWS){
        D3D12_RESOURCE_BARRIER b={0};
        b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource=p->tex;
        b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_DEST;
        b.Transition.StateAfter=D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        g.list->lpVtbl->ResourceBarrier(g.list,1,&b);
        if(tp_art.timing)fprintf(stderr,"[tp-page-ready] frame=%u id=%.12s\n",g_ld_frames,p->id);
    }
}

// A page turn can catch the upload mid-way. Use the remaining space in
// the current ring if possible. No partial texture may reach a descriptor.
static ID3D12Resource *tp_page_finish(const char *id,const u8 *pixels){
    for(int i=0;i<3;i++){
        tp_page_transfer *p=&tp_pages[i];
        if(!p->tex || memcmp(id,p->id,65))continue;
        if(p->row<TP_PAGE_ROWS){
            const u32 start=(g.upload_used+511u)&~511u;
            if((u64)start+(TP_PAGE_ROWS-p->row)*TP_PAGE_PITCH+(64u<<20)>UPLOAD_SIZE)
                return NULL;
            if(tp_art.timing)fprintf(stderr,"[tp-page-tail] frame=%u id=%.12s rows=%u\n",
                                      g_ld_frames,id,TP_PAGE_ROWS-p->row);
            while(p->row<TP_PAGE_ROWS)
                tp_page_copy(p,pixels,(g.upload_used+511u)&~511u);
        }
        return tp_page_consume(id);
    }
    return NULL;
}

static void tp_page_stage(void){
    tp_manual_pump();
    if(!tp_art.page_stage)return;
    const int startup=g_ld_frames<70;
    const int playing=tp_art.outlamp && tp_art.outlamp->seen;
    const int pressure=!playing && !tp_menu_can_keep(g_ld_frames);
    for(int i=0;i<3;i++){
        tp_page_transfer *p=&tp_pages[i];
        const u8 *pixels=NULL;
        const char *id=NULL;
        int menu=0;
        if(i<2){
            tp_art_item *item=playing?(i?NULL:tp_art.gameover):
                startup?tp_art.boot_first[i]:tp_art.manual_first[i];
            if(item && !item->seen && (playing || startup || g_ld_frames>=250)){
                pixels=item->base;
                id=item->id;
            }
        }else if(tp_manual.pending && tp_manual.pending==tp_manual.desired &&
                 InterlockedCompareExchange(&tp_manual.status,0,0)>0){
            /* The completed worker cannot recycle this buffer. Only the
             * renderer can take it or start another read, between calls. */
            pixels=tp_manual.pixels;
            id=tp_manual.pending->id;
        }else if(!playing && !startup && !tp_manual.pending){
            tp_art_item *item=tp_menu_large_card();
            if(item){
                pixels=item->base;
                id=item->id;
                menu=1;
            }
        }
        if(p->tex && (pressure || !pixels || memcmp(id,p->id,65) ||
                      (i==2 && g_ld_frames-p->started>450u))){
            if(g.n_retired_textures>=MAX_RETIRED_TEXTURES)continue;
            retire_texture(p->tex);
            /* Do not repeatedly upload a page the player hasn't requested. */
            p->tex=NULL;
            p->row=0;
            if(pressure){p->retry=1;p->started=g_ld_frames;}
        }
        if(pressure || !pixels || p->row==TP_PAGE_ROWS || g.upload_used>(4u<<20))continue;
        const u32 start=(g.upload_used+511u)&~511u;
        if((u64)start+TP_PAGE_STRIP*TP_PAGE_PITCH+(64u<<20)>UPLOAD_SIZE)return;
        if(!p->tex){
            if(!memcmp(id,p->id,65) && (!p->retry || g_ld_frames-p->started<60u))continue;
            if((menu && !tp_menu_spare(1536)) || !tp_page_begin(p,id)){
                memcpy(p->id,id,65);
                p->retry=1;
                p->started=g_ld_frames;
                continue;
            }
            p->retry=0;
        }
        const int extra=startup && !playing && i<2 && start<=(1u<<20) &&
                        (u64)start+2*TP_PAGE_STRIP*TP_PAGE_PITCH+(64u<<20)<=UPLOAD_SIZE;
        tp_page_copy(p,pixels,start);
        if(extra && p->row<TP_PAGE_ROWS)
            tp_page_copy(p,pixels,(g.upload_used+511u)&~511u);
        return;
    }
}
