// US 01.00 shares three RGBA16F targets between the SPU grid and RSX.
// Keep them at the game's cell resolution, independent of output scale.
// Only the original pose can become input to the next simulation step.
#include "fluid_upload.inc"
enum { TP_FIELD_BYTES = 256*256*8 };
static int tp_fluid_on;
static struct {
    ID3D12Resource *buffer;
    unsigned mask;
    unsigned slot[3];
    u32 imported[3];
    u32 completed;
    u32 changed;
    u8 prior[3][TP_FIELD_BYTES];
} tp_field;

static int tp_field_index(u32 loc,u32 offset,u32 w,u32 h,DXGI_FORMAT format){
    if(!tp_fluid_on || loc!=1 || w!=256 || h!=256 ||
       format!=DXGI_FORMAT_R16G16B16A16_FLOAT)return -1;
    const u32 rel=offset-0x02608400u;
    return rel<=2*TP_FIELD_BYTES && !(rel%(u32)TP_FIELD_BYTES) ? (int)(rel/TP_FIELD_BYTES) : -1;
}
static int tp_field_id(const surface_t *s){
    return tp_field_index(s->location,s->offset,s->w,s->h,s->fmt);
}
static u32 tp_target_scale(const surface_t *s){
    return tp_field_id(s)>=0 ? 1u : tp_scale;
}
static u8* tp_field_ptr(int i){
    extern u32 cellGcmResolveIO(u32);
    const u32 off=0x02608400u+(u32)i*TP_FIELD_BYTES;
    const u32 ea=0x13408400u+(u32)i*TP_FIELD_BYTES;
    if(cellGcmResolveIO(off)!=ea || cellGcmResolveIO(off+TP_FIELD_BYTES-1)!=ea+TP_FIELD_BYTES-1)
        return NULL;
    return (u8*)guest_ptr(1,off,TP_FIELD_BYTES);
}
static void tp_field_init(void){
    if(getenv("TP_LEGACY_FLUID"))return;
    D3D12_HEAP_PROPERTIES heap={0};
    heap.Type=D3D12_HEAP_TYPE_READBACK;
    D3D12_RESOURCE_DESC d={0};
    d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width=3*TP_FIELD_BYTES;d.Height=1;
    d.DepthOrArraySize=d.MipLevels=d.SampleDesc.Count=1;
    d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if(FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev,&heap,D3D12_HEAP_FLAG_NONE,&d,
           D3D12_RESOURCE_STATE_COPY_DEST,NULL,&IID_ID3D12Resource,(void**)&tp_field.buffer))){
        fprintf(stderr,"[tp-fluid-fail] readback allocation\n");
        return;
    }
    tp_fluid_on=1;
    fprintf(stderr,"[tp-field] enabled native 256x256 RGBA16F\n");
}
static void tp_field_close(void){
    tp_fluid_on=0;
    if(tp_field.buffer)tp_field.buffer->lpVtbl->Release(tp_field.buffer);
    memset(&tp_field,0,sizeof(tp_field));
}
static void tp_field_import(u32 slot){
    if(!tp_fluid_on || slot>=g.n_surfaces)return;
    surface_t *s=&g.surfaces[slot];
    int i=tp_field_id(s);
    if(i<0 || (tp_field.mask&(1u<<i)) || tp_field.imported[i]==g_ld_frames+1)return;
    u8 *data=tp_field_ptr(i);
    D3D12_RESOURCE_STATES state=D3D12_RESOURCE_STATE_RENDER_TARGET;
    if(!data)return;
    memcpy(tp_field.prior[i],data,TP_FIELD_BYTES);
    if(!tp_fluid_upload(s->tex,tp_field.prior[i],&state)){
        fprintf(stderr,"[tp-fluid-fail] upload frame=%u grid=%d\n",g_ld_frames,i);
        return;
    }
    ld_surface_note_write(slot,LD_SURFACE_WRITE_COPY);
    tp_field.imported[i]=g_ld_frames+1;
}
static void tp_field_written(u32 slot){
    if(!tp_fluid_on || slot>=g.n_surfaces)return;
    int i=tp_field_id(&g.surfaces[slot]);
    if(i<0)return;
    if(tp_field.imported[i]!=g_ld_frames+1){
        if(tp_field_ptr(i))fprintf(stderr,"[tp-fluid-fail] missing import frame=%u grid=%d\n",g_ld_frames,i);
        return;
    }
    tp_field.slot[i]=slot;
    tp_field.mask|=1u<<i;
}
static void tp_field_copy_out(void){
    for(int i=0;i<3;i++)if(tp_field.mask&(1u<<i)){
        ID3D12Resource *rt=g.surfaces[tp_field.slot[i]].tex;
        D3D12_RESOURCE_BARRIER b={0};
        b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource=rt;
        b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore=D3D12_RESOURCE_STATE_RENDER_TARGET;
        b.Transition.StateAfter=D3D12_RESOURCE_STATE_COPY_SOURCE;
        g.list->lpVtbl->ResourceBarrier(g.list,1,&b);
        D3D12_TEXTURE_COPY_LOCATION from={0},to={0};
        from.pResource=rt;
        from.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        to.pResource=tp_field.buffer;
        to.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        to.PlacedFootprint.Offset=i*TP_FIELD_BYTES;
        D3D12_SUBRESOURCE_FOOTPRINT *fp=&to.PlacedFootprint.Footprint;
        fp->Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        fp->Width=fp->Height=256;fp->Depth=1;fp->RowPitch=2048;
        g.list->lpVtbl->CopyTextureRegion(g.list,&to,0,0,0,&from,NULL);
        b.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_SOURCE;
        b.Transition.StateAfter=D3D12_RESOURCE_STATE_RENDER_TARGET;
        g.list->lpVtbl->ResourceBarrier(g.list,1,&b);
    }
}
static void tp_field_complete(unsigned reason){
    const u32 mask=tp_field.mask;
    tp_field.mask=0;
    u8 *bytes=NULL;
    if(FAILED(tp_field.buffer->lpVtbl->Map(tp_field.buffer,0,NULL,(void**)&bytes))){
        fprintf(stderr,"[tp-fluid-fail] readback map\n");
        return;
    }
    for(int i=0;i<3;i++)if(mask&(1u<<i)){
        u8 *dst=tp_field_ptr(i);
        if(g_ld_frames>=2160 && g_ld_frames<2164 && getenv("TP_TRACE_FLUID")){
            // Guest input is big endian, mapped GPU data is little endian.
            char path[96];
            snprintf(path,sizeof(path),"grid-%u-%d.raw",g_ld_frames,i);
            FILE *dump=fopen(path,"wb");
            if(dump){
                fwrite(tp_field.prior[i],1,TP_FIELD_BYTES,dump);
                fwrite(bytes+i*TP_FIELD_BYTES,1,TP_FIELD_BYTES,dump);
                fclose(dump);
            }
        }
        // A newer SPU output wins over a stale copy. Never publish to a
        // remapped address or overwrite a grid changed since import.
        if(dst && !memcmp(dst,tp_field.prior[i],TP_FIELD_BYTES))
            tp_fluid_swap16(dst,bytes+i*TP_FIELD_BYTES,TP_FIELD_BYTES);
        else ++tp_field.changed;
        tp_field.imported[i]=0;
    }
    D3D12_RANGE empty={0,0};
    tp_field.buffer->lpVtbl->Unmap(tp_field.buffer,0,&empty);
    if(++tp_field.completed<5 || tp_field.completed%240==0)
        fprintf(stderr,"[tp-field] frame=%u mask=%x reason=%u completed=%u changed=%u\n",
                g_ld_frames,mask,reason,tp_field.completed,tp_field.changed);
}
