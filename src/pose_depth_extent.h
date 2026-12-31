/* Guest pixels, before render scaling. Keep the sampler and the DSV in
 * agreement. These dedicated buffers are relocated with the regional layout. */
static int tp_depth_shape(u32 offset,u32 w,u32 h) {
    switch(offset) {
    case 0x06a59000: case 0x08d39000: return w==960 && h==540;
    case 0x08019000: case 0x08799000: case 0x083d9000: case 0x08b59000:
        return w==640 && h==360;
    case 0x07439000: return w==1024 && h==1024;
    case 0x08f59000: return w==256 && h==256;
    case 0x07339000: return w==512 && h==512;
    case 0x08f99000: case 0x08fa9000: return w==16 && h==16;
    default: return 0;
    }
}

/* The shared buffer at zero changes shape between passes. Never shrink it
 * or assume the clip alone covers an attached colour target. */
static void tp_depth_extent(u32 location,u32 offset,u32 w,u32 h,
                            const u32 *targets,u32 count,u32 *out_w,u32 *out_h) {
    int fixed=!location && count && tp_depth_shape(offset,w,h);
    u32 rw=w,rh=h;
    for(u32 i=0;i<count;i++) {
        if(targets[i]>=g.n_surfaces) {fixed=0;continue;}
        const surface_t *s=&g.surfaces[targets[i]];
        if(rw<s->w)rw=s->w;
        if(rh<s->h)rh=s->h;
    }
    if(!fixed || rw!=w || rh!=h) {
        if(rw<g.width)rw=g.width;
        if(rh<g.height)rh=g.height;
    }
    *out_w=rw;
    *out_h=rh;
}
