/* BC1/2/3 go to the GPU compressed. Only expand level zero when exporting.
 * Preserve BC1 transparency and use four-colour mode for BC2/3. */
static void tp_art_bc(const u8 *p,u32 fmt,u32 remap,u8 *dst,u32 pitch) {
    const u8 *c=p+(fmt==TEX_FMT_DXT1?0:8);
    u16 a,b;
    u32 indices;
    memcpy(&a,c,2); memcpy(&b,c+2,2); memcpy(&indices,c+4,4);
    u8 rgb[4][3]={{0}};
    for (u32 k=0;k<2;k++) {
        u16 v=k?b:a;
        u32 r=v>>11,g6=(v>>5)&63,bl=v&31;
        rgb[k][0]=(u8)((r<<3)|(r>>2));
        rgb[k][1]=(u8)((g6<<2)|(g6>>4));
        rgb[k][2]=(u8)((bl<<3)|(bl>>2));
    }
    const int three=fmt==TEX_FMT_DXT1 && a<=b;
    for (u32 k=0;k<3;k++) {
        unsigned x=rgb[0][k],y=rgb[1][k];
        rgb[2][k]=(u8)(three?(x+y)/2:(2*x+y+1)/3);
        rgb[3][k]=(u8)(three?0:(x+2*y+1)/3);
    }
    u8 at[8]={0};
    u64 bits=0;
    if (fmt==TEX_FMT_DXT45) {
        at[0]=p[0]; at[1]=p[1];
        u32 n=at[0]>at[1]?7:5;
        for (u32 i=1;i<n;i++) at[i+1]=(u8)(((n-i)*at[0]+i*at[1]+n/2)/n);
        if (n==5) { at[6]=0; at[7]=255; }
        memcpy(&bits,p+2,6);
    } else if (fmt==TEX_FMT_DXT23) memcpy(&bits,p,8);
    for (u32 i=0;i<16;i++) {
        u32 m=(indices>>(2*i))&3;
        u8 alpha=three && m==3 ? 0 : 255;
        if (fmt==TEX_FMT_DXT23) alpha=(u8)(((bits>>(4*i))&15)*17);
        if (fmt==TEX_FMT_DXT45) alpha=at[(bits>>(3*i))&7];
        u8 s[4]={alpha,rgb[m][0],rgb[m][1],rgb[m][2]};
        u8 *out=dst+(i/4)*pitch+(i%4)*4;
        for (u32 j=0;j<4;j++) out[j]=remap_comp(s,remap,(j+1)&3);
    }
}
