/* Read-only capture for rejected point and line groups in the water stage. */
if (tp_water_trace.mode == 2 && (prim==1 || prim==2) && dc.n_source_refs==256 &&
    g_ld_frames>=1440 && g_ld_frames<=3240 && !(g_ld_frames%10) &&
    ld_vertex_compact_payload() && dc.n_verts && dc.compact_verts &&
    used_layout.stride>=16 && used_layout.slot_by_attr[0]==0) {
    static u64 keys[16];
    static u32 key_count;
    const u64 key=live_legacy_pso_key();
    u32 k=0;
    while(k<key_count && keys[k]!=key)++k;
    if(k==key_count && k<16) {
        keys[key_count++]=key;
        u32 start=rsx_dsp_vp_start(&g.rsx), loc=0;
        const u8 *vu=start<RSX_DSP_VP_INSTR ? (const u8*)(g.rsx.vp+start*4) : NULL;
        u32 vlen=vu?16*rsx_vp_program_size_instrs(vu,(RSX_DSP_VP_INSTR-start)*16):0;
        u32 off=rsx_dsp_fragment_program(&g.rsx,&loc);
        const u8 *fu=guest_ptr(loc,off,16);
        u32 flen=fu?rsx_fp_program_size(fu,0x10000):0;
        if(flen)fu=guest_ptr(loc,off,flen);
        for(int i=0;i<2;++i) {
            char path[80];
            snprintf(path,sizeof(path),"water-points-%016llx.%s.bin",(unsigned long long)key,i?"fp":"vp");
            FILE *out=fopen(path,"wb");
            if(out) {
                if(!i && vu && vlen)fwrite(vu,1,vlen,out);
                if(i && fu && flen)fwrite(fu,1,flen,out);
                fclose(out);
            }
        }
    }
    rsx_dsp_surface dst;
    rsx_dsp_get_surface(&g.rsx,&dst);
    rsx_dsp_vertex_attr pos;
    rsx_dsp_get_vertex_attr(&g.rsx,0,&pos);
    render_state_t state;
    decode_render_state(&state);
    if(g_ld_frames==1690 || g_ld_frames==1770 || g_ld_frames==1860) {
        char name[80];
        snprintf(name,sizeof(name),"water-points-%u.bin",g_ld_frames);
        FILE *dump=fopen(name,"ab");
        if(dump) {
            u32 attrs=0;
            for(u32 a=0;a<used_layout.count;++a)attrs|=1u<<used_layout.attrs[a];
            u32 hdr[12]={(u32)key,(u32)(key>>32),prim,pos.offset,dc.n_verts,used_layout.stride,
                         attrs,rsx_dsp_shader_control(&g.rsx),rsx_dsp_reg(&g.rsx,0x1ee0),
                         rsx_dsp_reg(&g.rsx,0x1ee4),rsx_dsp_reg(&g.rsx,0x1ee8),rsx_dsp_reg(&g.rsx,0x1ff4)};
            fwrite(hdr,sizeof(hdr),1,dump);
            fwrite(g.rsx.constants,sizeof(g.rsx.constants),1,dump);
            fwrite(dc.compact_verts,used_layout.stride,dc.n_verts,dump);
            fclose(dump);
        }
    }
    float xyz[4],lo[3]={1e20f,1e20f,1e20f},hi[3]={-1e20f,-1e20f,-1e20f};
    for(u32 j=0;j<dc.n_verts;++j) {
        memcpy(xyz,(const u8*)dc.compact_verts+j*used_layout.stride,16);
        for(int a=0;a<3;++a) {
            if(xyz[a]<lo[a])lo[a]=xyz[a];
            if(xyz[a]>hi[a])hi[a]=xyz[a];
        }
    }
    fprintf(stderr,"[tp-water-points] frame=%u prim=%u off=%08x dst=%08x z=%08x key=%016llx "
                   "size=%08x ctrl=%08x vpout=%08x color=%x blend=%u:%x/%x n=%u stride=%u "
                   "lo=%.4g,%.4g,%.4g hi=%.4g,%.4g,%.4g\n",
            g_ld_frames,(u32)prim,pos.offset,dst.color_offset[0],dst.zeta_offset,(unsigned long long)key,
            rsx_dsp_reg(&g.rsx,0x1ee0),rsx_dsp_reg(&g.rsx,0x1ee8),rsx_dsp_reg(&g.rsx,0x1ff4),
            state.color_mask,state.blend_enable,state.sf_rgb,state.df_rgb,dc.n_verts,used_layout.stride,
            lo[0],lo[1],lo[2],hi[0],hi[1],hi[2]);
}
