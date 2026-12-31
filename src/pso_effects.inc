/* Postprocess HLSL depends on the internal resolution. When moving between
 * scales, reconstruct the other scales' source keys using the same generators
 * as the renderer. Only adapt the validated in-memory warm-up hints. The live
 * draw still requires a complete descriptor match, including bytecode. */
static u32 tp_pso_effect(tp_pso_row *rows,u32 count,const char *previous,int length,
                         const char *active) {
    if(length<=0 || !active || !*active)return 0;
    const u64 old=fnv1a(previous,(u32)length,1469598103934665603ull);
    const u32 n=(u32)strlen(active);
    const u64 key=fnv1a(active,n,1469598103934665603ull);
    if((old==key && (u32)length==n) || !tp_pso_blob(&g.ps_blobs,key,n))return 0;
    u32 changed=0;
    for(u32 i=0;i<count;i++){
        tp_pso_recipe *r=&rows[i].recipe;
        if(r->ps!=old || r->np!=(u32)length)continue;
        r->ps=key;
        r->np=n;
        rows[i].check=tp_pso_check(r);
        ++changed;
    }
    return changed;
}

static u32 tp_pso_rescale(tp_pso_row *rows,u32 count) {
    char first[HK_DROPS_CAPACITY],second[HK_DROPS_CAPACITY];
    u32 changed=0;
    for(unsigned scale=1;scale<=4;scale++){
        if(scale==tp_scale)continue;
        if(tp_focus_enabled)for(unsigned pass=0;pass<3;pass++){
            const char *active=tp_focus_src[pass];
            const char *marker=strstr(active,"\n#define SCALE ");
            if(!marker)continue;
            const char *digit=marker+strlen("\n#define SCALE ");
            size_t n=strlen(active);
            if(*digit!=(char)('0'+tp_scale) || digit[1]!='\n' || n>=sizeof(first))continue;
            memcpy(first,active,n+1);
            first[digit-active]=(char)('0'+scale);
            changed+=tp_pso_effect(rows,count,first,(int)n,active);
        }
        if(hk_shadow_ready)for(unsigned axis=HK_SHADOW_X;axis<=HK_SHADOW_Y;axis++){
            int n=hk_shadow_source(first,sizeof(first),axis,scale);
            changed+=tp_pso_effect(rows,count,first,n,hk_shadow_text[axis-1]);
        }
        if(!hk_drops_original || !hk_drops_weights(scale).radius)continue;
        int n=hk_drops_source(first,sizeof(first),hk_drops_original,scale);
        if(n && hk_corner_ok){
            int m=hk_corner_source(second,sizeof(second),first,scale);
            changed+=tp_pso_effect(rows,count,second,m,hk_corner_text);
        }
        changed+=tp_pso_effect(rows,count,first,n,hk_drops_text);
        if(!hk_edge_origin)continue;
        n=hk_edge_source(first,sizeof(first),hk_edge_origin,scale);
        if(n && hk_line_enabled){
            int m=hk_waterline_source(second,sizeof(second),first);
            changed+=tp_pso_effect(rows,count,second,m,hk_edge_text);
        }else if(!hk_line_enabled){
            changed+=tp_pso_effect(rows,count,first,n,hk_edge_text);
        }
    }
    return changed;
}
