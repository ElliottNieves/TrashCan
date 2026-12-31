/* The packed A8R8G8B8 depth path reads the original DSV directly. Track
 * clip growth even when there has never been an ordinary R32 consumer. */
static u8 tp_r32_failed[MAX_SURFACES];
static void zdepth_grow_snapshot(u32 i,u32 w,u32 h){
    zdepth_t *z=&g.zdepths[i];
    if(w>z->w)w=z->w;
    if(h>z->h)h=z->h;
    if(w<z->snapshot_w)w=z->snapshot_w;
    if(h<z->snapshot_h)h=z->snapshot_h;
    if(w==z->snapshot_w && h==z->snapshot_h)return;
    if(z->snapshot){
        tp_allocate_r32(i,w,h);
    }else{
        z->snapshot_w=w;
        z->snapshot_h=h;
    }
}

static int tp_r32_ready(u32 i){
    zdepth_t *z=&g.zdepths[i];
    if(!z->tex || (!z->had_write && !z->snapshot_valid) || tp_r32_failed[i])return 0;
    if(!z->snapshot){
        tp_allocate_r32(i,z->snapshot_w,z->snapshot_h);
        /* A failed first allocation keeps the guest path for this DSV.
         * Avoid an allocation retry on every draw under memory pressure. */
        if(!z->snapshot)tp_r32_failed[i]=1;
    }
    return z->snapshot!=NULL;
}
