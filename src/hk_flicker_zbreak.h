#pragma once
/* Isolated disjoint program transitions. Requires both geometry signatures,
 * the live depth topology, identity of the current world, and proof of the
 * previous colour program. Depth is never rewritten after binding. */
static const u32 tp_hk_break_mesh[][9]={
    {0xbebc17a9u,0x3e570a3du,0xbe5930beu,0xbed70a3du,0x3e60b780u,0x00000000u,0xbeba3ad2u,0x3e60b780u,0xbe570a3du},
    {0xbe2deca2u,0x3f2328fau,0x3e96ae19u,0xbe969f6bu,0x3f2328fau,0x3e2e09ffu,0xbe969f6bu,0x3f219147u,0x3e2e09ffu},
    {0x3e14195du,0xbe5cefaau,0xbdd39086u,0x3e1b317fu,0xbddbdc6au,0xbdda8a40u,0x3e14195du,0xbe5cefaau,0x3dd2862fu},
    {0x3ddba776u,0xbeb505d1u,0x3cf09fa5u,0x3ddba776u,0xbeb505d1u,0xbcf09fa5u,0x3dadb941u,0xbe80c1dbu,0x3be392e2u},
    {0x3dc37bd0u,0xbf09694du,0xbeb65b85u,0x3dca6c1au,0xbe89693cu,0xbebcfbb9u,0x3da6594bu,0xbf09694du,0xbe9b397eu},
    {0x3dbe071cu,0xbf09694du,0x3eb822bcu,0x3de202dau,0xbe89693cu,0x3ed9e4d6u,0xbdbe071cu,0xbf09694du,0x3eb822bcu},
    {0xbdc172acu,0x3f0f7b6cu,0xbe9c86f0u,0xbdc357a3u,0x3f0ec94bu,0xbe997247u,0x3d6d3a60u,0x3f10282cu,0xbe997247u},
    {0x3de56042u,0x80000000u,0xbe46a551u,0x3dd3eab3u,0x3daf8e7eu,0xbe37863cu,0x3e46a551u,0x80000000u,0xbde56042u},
    {0xbd8db728u,0x3e53ea70u,0x3d535009u,0xbd4c5c9au,0x3e1ccff2u,0x3d25a9a8u,0xbdc15fccu,0x3e3ffc98u,0x3d877b39u}
};
static struct {u32 frame,bank;int prior;} tp_hk_displaced;
static int tp_hk_zbreak(u32 depth,u32 tex,u64 shader,const float *m,int moved,float *out,
                       u32 vertices,u32 indices,u32 stride,const void *xyz){
    if(depth!=0x08d39000 || shader!=UINT64_C(0x9a132be93c06f985) || stride!=32 || !xyz ||
       tp_hk_flicker_mode!=1 || tp_identity || !tp_world_match || !tp_score_motion ||
       tp_pan.state>0)return 0;
    int from,to;
    const u64 cv=UINT64_C(0xc121a02fd0c6817f),fv=UINT64_C(0x78437a03618a2949),
        other=UINT64_C(0xb2729beb46a44e98);
    u64 expected=cv;
    if(tex==0x02dd2c00 && vertices==333 && indices==882){to=0;from=1;expected=fv;}
    else if(tex==0x00ce6100 && vertices==64 && indices==159){to=2;from=3;}
    else if(tex==0x01520600 && vertices==91 && indices==168){to=4;from=5;}
    else if(tex==0x00166900 && vertices==87 && indices==156){to=4;from=6;}
    else if(tex==0x02ddac00 && vertices==42 && indices==72){to=7;from=8;expected=fv;}
    else if(tex==0x02ddac00 && vertices==62 && indices==78 && !moved){to=8;from=8;expected=fv;}
    else return 0;
    const tp_pose_set *now=tp_history+tp_history_index,*prev=tp_history+(1-tp_history_index);
    if(now->count<3 || now->count>=4096 || prev->count<2 || prev->count>=4096 ||
       tp_world_stage(now)!=0x0013e900 || tp_world_stage(prev)!=0x0013e900)return 0;
    const unsigned i=now->count-1;
    const tp_observed *d=now->entries+i;
    if(d->tex!=tex || d->shader!=shader || d->depth!=depth || memcmp(m,d->m,64) ||
       memcmp(xyz,tp_hk_break_mesh[to],12) ||
       memcmp(&tp_world_meshes[tp_history_index][i],tp_hk_break_mesh[to],36))return 0;
    int link=tp_pose_links[i];
    if(to==8){
        if(link!=-4 || tp_hk_displaced.frame!=tp_history_frame ||
           tp_hk_displaced.bank!=tp_history_index)return 0;
        link=tp_hk_displaced.prior;
    }else if(!moved || !memcmp(m,out,64))return 0;
    if(link<=0 || (unsigned)link>prev->count)return 0;
    const tp_observed *p=prev->entries+link-1;
    if(p->tex!=tex || p->depth!=depth || p->shader!=shader ||
       memcmp(&tp_world_meshes[1-tp_history_index][link-1],tp_hk_break_mesh[from],36) ||
       !tp_prior_coloured(prev,tex,expected,p->m) ||
       tp_prior_coloured(prev,tex,expected==fv?cv:fv,p->m) ||
       tp_prior_coloured(prev,tex,other,p->m))return 0;
    if(to==8){
        float mid[16];
        if(!(tp_distance(p->m,m)<.025f) || !tp_half_pose(mid,p->m,m))return 0;
        memcpy(out,m,192);memcpy(out,mid,64);
        tp_hk_zrecords[i]=(tp_hk_zrecord){tp_history_frame,vertices,indices,link};
        tp_hk_displaced.prior=0;
        return 1;
    }
    if(to==7){
        if(!(tp_distance(p->m,m)>1.f))return 0;
        tp_hk_displaced.frame=tp_history_frame;
        tp_hk_displaced.bank=tp_history_index;
        tp_hk_displaced.prior=link;
    }
    tp_hk_zrecords[i]=(tp_hk_zrecord){tp_history_frame,vertices,indices,0};
    memcpy(out,m,192);
    return 1;
}
