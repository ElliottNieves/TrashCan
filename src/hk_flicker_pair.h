#pragma once
/* Stage 3. The first local triangles also occur on an intact prop.
 * Only hold the observed clipped topology after the two linked parent
 * signatures and their common intact colour and depth are proved. Keep
 * the primary bank and the guest history completely unchanged. */
static const u32 tp_hk_pair_sig[4][9]={
    {0xbc93b7d8u,0x3e43d74du,0x3e3a43feu,0xbc93b7d8u,0x3e43d74du,0x3e233094u,0xbe01c001u,0x3e00c6f8u,0x3e3a43feu},
    {0xbeb9d10bu,0xbe58cc14u,0x3e3a43feu,0xbebaf662u,0xbdba31a5u,0x3e3a43feu,0xbec03793u,0xbe503ea7u,0x3e3a43feu},
    {0x3e5cbd12u,0x3e86616bu,0x3e860aa6u,0xbee27daau,0x3e86616bu,0x3e860aa6u,0x3e514e3cu,0x3e7f950cu,0x3e860aa6u},
    {0xbeef6944u,0xbe8969a1u,0x3e828f5cu,0xbeef6944u,0x3e8969a1u,0x3e828f5cu,0xbef0d845u,0xbe89f57bu,0x3e86e979u}
};
static struct {
    u32 frame,bank,base,old0,count;
    float key[2][16];
} tp_hk_pair_state;

/* Called immediately after tp_hk_flicker_fix, before any pose upload. */
static int tp_hk_pair_fix(u32 depth,u32 tex,u64 shader,const float *m,int moved,float *out,
                          u32 vertices,u32 indices,u32 stride){
    if(tex!=0x00cdc100 || !moved || tp_hk_flicker_mode!=1 || tp_identity ||
       !tp_world_match || !tp_score_motion || tp_pan.state>0)return 0;
    const int z=depth==0x08d39000 && shader==UINT64_C(0x9a132be93c06f985);
    const int c=depth==0x06a59000 && shader==UINT64_C(0xc121a02fd0c6817f);
    if(!z && !c)return 0;
    const tp_pose_set *now=&tp_history[tp_history_index],*prev=&tp_history[1-tp_history_index];
    if(now->count<3 || now->count>=4096 || prev->count<4 || prev->count>=4096 ||
       tp_world_stage(now)!=0x0013e900 || tp_world_stage(prev)!=0x0013e900)return 0;
    const u32 i=now->count-1;
    const tp_observed *d=now->entries+i;
    if(d->tex!=tex || d->shader!=shader || d->depth!=depth || memcmp(d->m,m,64))return 0;
    if(tp_hk_pair_state.frame!=tp_history_frame || tp_hk_pair_state.bank!=tp_history_index){
        tp_hk_pair_state.count=0;
        tp_hk_pair_state.frame=tp_history_frame;
        tp_hk_pair_state.bank=tp_history_index;
    }
    if(c){
        /* If this variant later proves intact, do not let a held depth
         * diverge from its matching colour. Never touch a neighbour. */
        for(unsigned j=0;j<tp_hk_pair_state.count;j++){
            u32 idx=tp_hk_pair_state.base+j;
            if(idx>=i || memcmp(m,tp_hk_pair_state.key[j],64))continue;
            const tp_observed *p=now->entries+idx;
            if(p->tex!=tex || p->depth!=0x08d39000 ||
               p->shader!=UINT64_C(0x9a132be93c06f985) || memcmp(p->m,m,64) ||
               memcmp(&tp_world_meshes[tp_history_index][idx],tp_hk_pair_sig[j],36))continue;
            memcpy(out,m,192);
            return 1;
        }
        return 0;
    }
    unsigned part=tp_hk_pair_state.count;
    if(stride!=32 || part>=2 || (part ? vertices!=123 || indices!=147 :
            vertices!=82 || indices!=159))return 0;
    if(memcmp(&tp_world_meshes[tp_history_index][i],tp_hk_pair_sig[part],36))return 0;
    int k=tp_pose_links[i];
    if(k<2 || (u32)k>prev->count || !tp_hk_material_piece(now,prev,i))return 0;
    u32 base=(u32)k-2+part;
    if(base<2 || base+1>=prev->count)return 0;
    const tp_observed *a=prev->entries+base,*b=a+1;
    if(a->depth!=depth || b->depth!=depth || a->tex!=tex || b->tex!=tex ||
       a->shader!=shader || b->shader!=shader || memcmp(a->m,b->m,64) ||
       memcmp(&tp_world_meshes[1-tp_history_index][base],tp_hk_pair_sig[2],36) ||
       memcmp(&tp_world_meshes[1-tp_history_index][base+1],tp_hk_pair_sig[3],36))return 0;
    if(part && (i!=tp_hk_pair_state.base+1 || tp_hk_pair_state.old0!=base ||
                !memcmp(m,tp_hk_pair_state.key[0],64)))return 0;
    if(!part){
        tp_hk_pair_state.base=i;
        tp_hk_pair_state.old0=base;
    }
    memcpy(tp_hk_pair_state.key[part],m,64);
    ++tp_hk_pair_state.count;
    memcpy(out,m,192);
    return 1;
}
