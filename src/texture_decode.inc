/* The X and Y bits occupy disjoint positions in an RSX Morton address.
 * Subtracting the axis mask and masking again carries across its gaps.
 * Compute those masks once for the level, including rectangular mips. */
static void tp_decode_level(u8 *dst,const u8 *src,u32 width,u32 height,
                            u32 lw,u32 lh,u32 pitch,u32 bytes,int linear,
                            u32 fmt,u32 remap) {
    const int argb=fmt==TEX_FMT_A8R8G8B8 && bytes==4 && remap==0xaae4;
    const u32 mx=linear?0:morton_index(~0u,0,lw,lh);
    const u32 my=linear?0:morton_index(0,~0u,lw,lh);
    u32 iy=0;
    for(u32 y=0;y<height;y++,iy=(iy-my)&my) {
        const u8 *row=linear?src+(size_t)y*pitch:src+(size_t)iy*bytes;
        u8 *out=dst+(size_t)y*width*4;
        if(linear && fmt==TEX_FMT_A8R8G8B8 && bytes==4 && remap==0xaa1b){
            for(u32 x=0;x<width;x++){
                const u8 *p=row+4*x;
                out[4*x]=p[2];out[4*x+1]=p[1];out[4*x+2]=p[0];out[4*x+3]=p[3];
            }
        } else if(argb && linear) {
            for(u32 x=0;x<width;x++) {
                u32 word;
                memcpy(&word,row+4*x,4);
                word=(word>>8)|(word<<24);
                memcpy(out+4*x,&word,4);
            }
        } else if(argb) {
            for(u32 x=0,ix=0;x<width;x++,ix=(ix-mx)&mx) {
                u32 word;
                memcpy(&word,row+(size_t)ix*4,4);
                word=(word>>8)|(word<<24);
                memcpy(out+4*x,&word,4);
            }
        } else {
            for(u32 x=0,ix=0;x<width;x++,ix=(ix-mx)&mx)
                decode_texel(fmt,row+(size_t)(linear?x:ix)*bytes,remap,out+4*x);
        }
    }
}
