// Called once per submitted draw. The same xf reaches the original and
// every extra pose bank. Shadow maps, full-surface copies and blur kernels
// have their own coordinate systems and must not be reframed.
int tp_reframe=0;
if(tp_screen.active && ((Wv==960 && Hv==540) || (Wv==640 && Hv==360))){
    const u32 z=sf.zeta_offset,dst=sf.color_offset[0];
    const u64 shader=g_ld_current_pso.vp_hash;
    rsx_dsp_texture first;
    rsx_dsp_get_texture(&g.rsx,0,&first);
    const int screen_source=first.enabled && first.location==0 &&
        ((first.offset>=0x06839000 && first.offset<=0x08fa9000 && first.width*9==first.height*16) ||
          first.offset==0x02708400 || first.offset==0x02688400 || first.offset==0x02608400);
    const int screen_quad=n_tri==6 && uploaded_vertices<=6;
    if(z==0x08d39000 || z==0x06a59000)tp_reframe=1;
    else if(dst==0x06f19000 || dst==0x06839000 || Wv==640){
        if(!screen_quad || !screen_source)tp_reframe=1;
    }
    if(screen_quad && tp_reframe){
        const u64 key=live_legacy_pso_key();
        if(shader==UINT64_C(0x612fb0cedcfe7b97) || key==UINT64_C(0x6204798c8b833867) ||
           key==UINT64_C(0xc7f812e46d65d107))tp_reframe=0;
    }
    if(tp_reframe){
        tp_screen_transform(xf);
        // These authored backdrops terminate just outside the original
        // camera. Isotropically overscan only the distant scenery so its
        // finite edges cannot show through the uncovered sides and corners.
        const int title=(first.offset==0x002cc800 && first.width==4096 && first.height==1024 && n_tri==174) ||
                        (first.offset==0x004cc800 && first.width==2048 && first.height==2048 &&
                         (n_tri==4269 || n_tri==54 || n_tri==804 || n_tri==969 || n_tri==1041));
        // The desktop, cabinet shell and seated character are a single
        // backdrop. Moving the wall alone exposes the missing inside faces
        // of the drawers. Include both passes of the character and chair.
        const int room=(shader==UINT64_C(0xb0963f6233166ec1) && first.width==2048 &&
            (first.offset==0x00bff600 || first.offset==0x006aa000 || first.offset==0x00954b00)) ||
            ((shader==UINT64_C(0x44e0e3086ab0948f) || shader==UINT64_C(0xdc80e67f96a16a40) ||
              shader==UINT64_C(0x9a132be93c06f985)) &&
             (first.offset==0x00239e00 || first.offset==0x00179e00 || first.offset==0x0037c900));
        // Isolate the menu's outer wall, ladder and mailbox. Leave the
        // central TV, its screen and the signs on the wider projection.
        const int wall=first.offset==0x00c5b900 && first.width==4096 && first.height==4096 &&
             (n_tri==96 || n_tri==1284 || n_tri==753 || n_tri==2130 || n_tri==66 ||
              n_tri==1458 || n_tri==1176 || n_tri==141 || n_tri==57 || n_tri==519 ||
              n_tri==63 || n_tri==435 || n_tri==270);
        if((title || room || wall) && (z==0x06a59000 || z==0x08d39000)){
            float zoom=1.f/fminf(tp_screen.x,tp_screen.y);
            xf[0]*=zoom;xf[1]*=zoom;
            if(title)xf[5]+=(zoom-1.f)*.46f*tp_screen.y;
        }
    }
}
