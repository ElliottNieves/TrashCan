#pragma once
/* The mechanical scoreboard wheels are attached to rigid pivots.
 * Recover the world origin and X axis from the actual projection, even in
 * the depth pass which does not upload each wheel's model matrix. Validate
 * both arrays and axis orientation before using a common camera. */
static int tp_hk_panel_slot(const float *a,const float *m){
    double origin[3]={0},axis[3]={0};
    for(unsigned r=0;r<3;r++){
        const float *p=a+4*r;
        const double d=tp_row_dot(p,p);
        if(!(d>.01 && d<100.))return 0;
        for(unsigned j=0;j<3;j++){
            const double k=p[j]/d;
            origin[j]+=k*((double)m[4*r+3]-p[3]);
            axis[j]+=k*m[4*r];
        }
    }
    if(!(fabs(axis[1])<.0001))return 0;
    /* The five status cells above the right rack have fixed pivots, with
     * independently rendered faces. The local transform can include a
     * small face offset (observed max .000622 units here, .000183 on
     * the lower rack). These tolerances are under 1/800 of the pitch.
     * Use the tight axis test independently of the origin tolerance. */
    /* An inset face behind the final status cell has a second fixed
     * pivot. Keep this independent from the main row, even on first
     * visibility when no corresponding prior orientation exists. */
    if(fabs(origin[0]-5.24666)<.00015 && fabs(origin[1]-2.44723)<.00015 &&
       fabs(origin[2]+.93676)<.00025 && fabs(axis[0]-.945518)<.0001 &&
       fabs(axis[2]-.325569)<.0001)return 42;
    if(fabs(origin[1]-2.448)<.00075 && origin[0]>5.24 && origin[0]<8.65 &&
       fabs(axis[0]-.945518)<.0001 && fabs(axis[2]-.325569)<.0001){
        int k=(int)((8.644633-origin[0])/.8509665+.5);
        if(k<=4 && fabs(origin[0]-(8.644633-k*.8509665))<.00075 &&
           fabs(origin[2]-(.252435-k*.2930117))<.00075)return 37+k;
        return 0;
    }
    /* Animated glyphs have a varying radius, but remain centered on
     * the same axle. Only use this fallback for a missed endpoint. */
    if(fabs(axis[0]-.945518)<.0001 && fabs(axis[2]-.325569)<.0001 &&
       origin[0]>5.1 && origin[0]<8.8 && origin[1]>2.2 && origin[1]<2.5){
        int k=(int)((8.644633-origin[0])/.8509665+.5);
        double dx=origin[0]-(8.644633-k*.8509665),dz=origin[2]-(.252435-k*.2930117);
        if(k<=4 && fabs(.945518*dx+.325569*dz)<.0002 && dx*dx+dz*dz<.0625)return 43+k;
    }
    if(fabs(axis[0]-.819152)<.0001 && fabs(axis[2]+.573577)<.0001 &&
       origin[0]<-4.66 && origin[0]>-6.60 && fabs(origin[1]-.53)<.002){
        int k=(int)((-4.6838765-origin[0])/.190453+.5);
        double dx=origin[0]-(-4.6838765-k*.190453),dz=origin[2]-(-.8733428+k*.1333565);
        if(k<=10 && fabs(.819152*dx-.573577*dz)<.0001 && dx*dx+dz*dz<.00015 &&
           dx*dx+dz*dz>.00002)return 48+k;
    }
    /* A newly exposed lower-right digit can be mid-turn for a single
     * update. Only recover a missing camera for an off-axis face lying
     * on a known spindle. Existing moving faces keep their animation. */
    if(fabs(axis[0]-.945518)<.0001 && fabs(axis[2]-.325569)<.0001 &&
       origin[0]>4.31 && origin[0]<9.33 && fabs(origin[1]-.531)<.17){
        int k=(int)((origin[0]-4.3711)/.2203057+.5);
        double dx=origin[0]-(4.3711+k*.2203057),dy=origin[1]-.531;
        double dz=origin[2]-(-1.112243+k*.0758575);
        double r2=dx*dx+dy*dy+dz*dz;
        if(k>=0 && k<=22 && fabs(.945518*dx+.325569*dz)<.0001 &&
           ((r2>.017 && r2<.020) || (r2>.0001 && r2<.00014)))return 60+k;
    }
    int right=origin[0]>0;
    if(right){
        if(!(fabs(axis[0]-.945518)<.0001 && fabs(axis[2]-.325569)<.0001 &&
             fabs(origin[1]-.531)<.00025 && origin[0]>4.36 && origin[0]<9.45))return 0;
        int k=(int)((origin[0]-4.3711)/.220306+.5);
        const double x=k==23?9.437944:4.3711+k*.2203057;
        const double z=k==23?.632414:-1.112243+k*.0758575;
        if(k>23 || fabs(origin[0]-x)>.00025 || !(fabs(origin[2]-z)<.00025))return 0;
        return 13+k;
    }
    if(!(fabs(axis[0]-.819152)<.0001 && fabs(axis[2]+.573577)<.0001 &&
         fabs(origin[1]-.53)<.00025 && origin[0]>-6.59 && origin[0]<-4.49))return 0;
    int k=(int)((-4.4935875-origin[0])/.190453+.5);
    const double x=k?-4.6838765-(k-1)*.190453:-4.4935875;
    const double z=k?-.8733428+(k-1)*.1333565:-1.0065846;
    if(k>11 || fabs(origin[0]-x)>.00025 || !(fabs(origin[2]-z)<.00025))return 0;
    return 1+k;
}

/* A reassigned texture or an extra draw on the depth page is not a
 * wheel identity. Recover a previous orientation only from the same
 * physical pivot on the old depth page. Both passes make the same choice,
 * including newly visible faces and repeated split draws. */
static const tp_observed *tp_hk_wheel_prior(const tp_pose_set *prev,
                    const tp_score_sheet *sheet,const float *key,int slot){
    if(!(fabsf(key[3])<1000.f))return NULL;
    if(!tp_camera_index.ready)tp_camera_prepare(prev);
    const int lo=(int)((key[3]-.00025f)*8.f),hi=(int)((key[3]+.00025f)*8.f);
    const tp_observed *best=NULL;
    float dist=1.e10f,next=1.e10f;
    for(int x=lo;x<=hi;x++)
    for(unsigned n=tp_camera_index.range[(u32)x&1023u];n;n=tp_camera_index.next_range[n-1]){
        const tp_observed *p=prev->entries+n-1;
        if(p->depth!=0x08d39000 || p->tex!=sheet->zpage ||
           p->shader!=UINT64_C(0x9a132be93c06f985) ||
           !(fabsf(p->m[3]-key[3])<.00025f && fabsf(p->m[7]-key[7])<.00025f &&
             fabsf(p->m[11]-key[11])<.00025f && fabsf(p->m[15]-key[15])<.00025f))continue;
        if(best && tp_camera_equal(best->m,p->m))continue;
        float d=tp_distance(p->m,key);
        if(d<dist){next=dist;dist=d;best=p;}
        else if(d<next)next=d;
    }
    /* For a pure rotation this distance is 1-cos(angle). Reject
     * ambiguous faces and turns of 55 degrees or more. */
    if(!(dist<.4264f && dist<next*.8f) ||
       tp_hk_panel_slot(prev->entries[0].m,best->m)!=slot)return NULL;
    return best;
}
/* Newly split pieces have no prior colour transform. Never pull their
 * depth back onto the unbroken object. These are exact three-position
 * fingerprints observed in the Stage 3 depth stream. The fourth also
 * occurs on intact objects and requires both matched siblings. */
static const u32 tp_hk_piece[8][9]={
    {0x3e39ea57u,0xbde2c450u,0x3cf43201u,0x3e324745u,0xbdb8e4b8u,0x3cf43201u,0x3e23076cu,0xbdd4fe7au,0x3cf43201u},
    {0xbeb65c92u,0xbf09694du,0x3dc36b90u,0xbebcf7a9u,0xbe89693cu,0x3dcaa9f8u,0xbe9b38d6u,0xbf09694du,0x3da66341u},
    {0xbe932032u,0x3ee7d7e4u,0xbe932032u,0xbe8ff92fu,0x3ef9afe2u,0xbe8ff92fu,0xbdd76816u,0x3ee7d7e4u,0xbec8fa37u},
    {0xbda6594bu,0xbf09694du,0xbe9b397eu,0xbdca6c1au,0xbe89693cu,0xbebcfbb9u,0xbdc37bd0u,0xbf09694du,0xbeb65b85u},
    {0xbe63454au,0xbf09694du,0x3e63415bu,0xbe8a5c81u,0xbe89693cu,0x3e8a515du,0xbe857d9eu,0xbf09694du,0x3e858080u},
    {0xbdc42e12u,0x3ef628edu,0xbeb70974u,0xbe85fe11u,0x3ef628edu,0xbe85fe11u,0xbdc8cb4bu,0x3ee450f0u,0xbebb57c5u},
    {0x3cb21816u,0xbf5063d0u,0x3bb34e77u,0x3b9c4546u,0xbf2c8db0u,0x3c2600b0u,0x3c4a70d2u,0xbf50ba52u,0x00000000u},
    {0xbc4e9a2cu,0xbf2d1633u,0x00000000u,0x3b9c4546u,0xbf2c7608u,0x3c2600b0u,0x3b9c4546u,0xbf2c7608u,0xbc2600b0u}
};
static int tp_hk_material_piece(const tp_pose_set *now,const tp_pose_set *prev,u32 i){
    const tp_observed *d=now->entries+i;
    const int k=tp_pose_links[i];
    if(k<=0 || (unsigned)k>prev->count)return 0;
    const tp_observed *old=prev->entries+k-1;
    if(d->tex!=old->tex || d->shader!=old->shader || old->depth!=d->depth ||
       !tp_world_valid(&tp_world_meshes[1-tp_history_index][k-1]) ||
       !memcmp(&tp_world_meshes[tp_history_index][i],&tp_world_meshes[1-tp_history_index][k-1],
               sizeof(tp_world_mesh)))return 0;
    return tp_prior_coloured(prev,d->tex,UINT64_C(0xc121a02fd0c6817f),old->m) &&
          !tp_prior_coloured(prev,d->tex,UINT64_C(0x78437a03618a2949),old->m);
}
static int tp_hk_new_piece(const tp_pose_set *now,const tp_pose_set *prev,u32 i){
    const tp_observed *d=now->entries+i;
    if((d->tex!=0xbf300 && d->tex!=0x1520600 && d->tex!=0x166900) ||
       d->depth!=0x08d39000 || d->shader!=UINT64_C(0x9a132be93c06f985) ||
       tp_world_stage(now)!=0x0013e900 || tp_world_stage(prev)!=0x0013e900)return 0;
    const tp_world_mesh *mesh=tp_world_meshes[tp_history_index]+i;
    if(d->tex==0xbf300){
        if(memcmp(mesh,tp_hk_piece[0],36)){
            int k=tp_pose_links[i];
            if(memcmp(mesh,tp_hk_piece[6],36) || k<=0 || (unsigned)k>prev->count ||
               memcmp(&tp_world_meshes[1-tp_history_index][k-1],tp_hk_piece[7],36))return 0;
        }
    }else if(memcmp(mesh,tp_hk_piece[1],36) && memcmp(mesh,tp_hk_piece[2],36) &&
             memcmp(mesh,tp_hk_piece[4],36) && memcmp(mesh,tp_hk_piece[5],36)){
        if(i<2 || memcmp(mesh,tp_hk_piece[3],36) || !tp_hk_material_piece(now,prev,i))return 0;
        const tp_observed *old=prev->entries+tp_pose_links[i]-1;
        for(unsigned j=1;j<=2;j++){
            const tp_observed *s=d-j;
            if(s->tex!=d->tex || s->depth!=d->depth || s->shader!=d->shader ||
               !memcmp(s->m,d->m,64) || !tp_hk_material_piece(now,prev,i-j) ||
               memcmp(prev->entries[tp_pose_links[i-j]-1].m,old->m,64))return 0;
        }
        if(!memcmp(d[-2].m,d[-1].m,64))return 0;
        for(unsigned k=1;k<=4;k+=3)
            if(!memcmp(mesh-2,tp_hk_piece[k],36) && !memcmp(mesh-1,tp_hk_piece[k+1],36))return 1;
        return 0;
    }
    return tp_hk_material_piece(now,prev,i);
}
static int tp_hk_flicker_mode=-1;
static int tp_hk_flicker_fix(u32 depth,u32 tex,u64 shader,const float *m,int moved,float *out){
    if(tp_hk_flicker_mode<0){
        const char *v=getenv("TP_PANEL_VIEW");
        tp_hk_flicker_mode=v && !strcmp(v,"1");
    }
    if(!tp_hk_flicker_mode || tp_identity || !tp_world_match || !tp_score_motion ||
       tp_pan.state>0)return 0;
    const tp_pose_set *now=&tp_history[tp_history_index],*prev=&tp_history[1-tp_history_index];
    if(now->count<3 || now->count>=4096 || prev->count<2 || prev->count>=4096)return 0;
    const tp_observed *d=now->entries+now->count-1;
    if(d->tex!=tex || d->depth!=depth || d->shader!=shader || memcmp(d->m,m,64))return 0;
    const int z=depth==0x08d39000 && shader==UINT64_C(0x9a132be93c06f985);
    const int colour=depth==0x06a59000 && shader==UINT64_C(0xc121a02fd0c6817f);
    if(z && moved && tp_hk_new_piece(now,prev,now->count-1)){
        memcpy(out,m,192);
        return 1;
    }
    /* A culled shard can consume the only complete mesh's depth link.
     * Recover that endpoint only for the identical intact triangle,
     * a proved mistaken link above and a short unambiguous step. */
    if(z && !moved && tex==0xbf300 && tp_pose_links[now->count-1]==-2 &&
       !memcmp(&tp_world_meshes[tp_history_index][now->count-1],tp_hk_piece[7],36)){
        const tp_observed *found=NULL;
        for(unsigned i=0;i+1<now->count;i++){
            if(now->entries[i].tex!=tex || now->entries[i].depth!=depth)continue;
            if(!memcmp(&tp_world_meshes[tp_history_index][i],tp_hk_piece[7],36))return 0;
            if(memcmp(&tp_world_meshes[tp_history_index][i],tp_hk_piece[6],36) ||
               !tp_hk_new_piece(now,prev,i))continue;
            if(found)return 0;
            found=prev->entries+tp_pose_links[i]-1;
        }
        if(!found || !(tp_distance(found->m,m)<.025f))return 0;
        for(unsigned i=0;i<prev->count;i++)
            if(&prev->entries[i]!=found && prev->entries[i].tex==tex &&
               prev->entries[i].depth==depth &&
               !memcmp(&tp_world_meshes[1-tp_history_index][i],tp_hk_piece[7],36))return 0;
        float mid[16];
        if(!tp_half_pose(mid,found->m,m))return 0;
        memcpy(out,m,192);
        memcpy(out,mid,64);
        return 1;
    }
    /* Culling can split a world-space stream into more draws. If the
     * projection still equals the complete submitted camera, there is no
     * per-object transform to guess. Keep original vertices and coverage.
     * Restrict the additional forms to missing endpoints in known passes. */
    const int held=!moved && tp_pose_links[now->count-1]==-2;
    const int stream=!moved && !memcmp(m,now->entries[0].m,64) &&
        ((depth==0x06a59000 && (shader==UINT64_C(0xb0963f6233166ec1) ||
                                shader==UINT64_C(0x3be75912687214f6))) ||
         (held && (z || colour || (depth==0x06a59000 &&
            (/* A 24-vertex stream above the Stage 3 pile inherits alternating
                render targets. It submits exactly the common world camera. */
             (shader==UINT64_C(0x8b75091e0c4462e2) &&
              (tex==0x07839000 || tex==0x07b39000)) ||
             shader==UINT64_C(0x44e0e3086ab0948f) ||
             shader==UINT64_C(0xb2729beb46a44e98) ||
             shader==UINT64_C(0xdc80e67f96a16a40))))));
    if(!z && !colour && !stream)return 0;
    const tp_score_sheet *sheet=tp_score_stage(now->entries[0].tex);
    if(!sheet)return 0;
    const u32 upper=sheet->zpage-0x2ce00u;
    u32 page=z?tex:sheet->zpage;
    if(!stream && z && tex!=sheet->zpage && tex!=upper)return 0;
    const float *a=now->entries[0].m,*b=prev->entries[0].m;
    if(stream && (memcmp(m,a,64) || sheet->anchor!=0x0247e100))return 0;
    if(colour && !stream){
        /* Do not identify wheels from colour textures. The two racks
         * have a common depth material but independent glyph atlases. */
        for(;;){
            u32 h=tp_material_bucket(0x08d39000,page,UINT64_C(0x9a132be93c06f985));
            unsigned k=now->exact[tp_exact_bucket(h,m)];
            for(;k;k=now->next_exact[k-1]){
                const tp_observed *p=&now->entries[k-1];
                if(p->depth==0x08d39000 && p->tex==page &&
                   p->shader==UINT64_C(0x9a132be93c06f985) && !memcmp(m,p->m,64))break;
            }
            if(k)break;
            if(page==upper)return 0;
            page=upper;
        }
    }
    if(!tp_world_stage(now) || tp_world_stage(prev)!=tp_world_stage(now))return 0;
    const int still=!memcmp(a,b,64);
    float mid[16];
    if(still){
        if(stream || memcmp(a,now->entries[1].m,64) ||
           memcmp(b,prev->entries[1].m,64))return 0;
        memcpy(mid,a,64);
    }else if(!tp_view_anchors(now,prev,tp_pose_links) ||
             !(tp_distance(b,a)<12.25f) || !tp_half_pose(mid,b,a))return 0;
    if(stream){
        memcpy(out,m,192);
        memcpy(out,mid,64);
        return 1;
    }
    const int slot=tp_hk_panel_slot(a,m);
    if(!slot || (slot>=37 && slot<48)!=(page==upper))return 0;
    if(slot>=43 && (moved || still))return 0;
    float stationary[16];
    if(still)memcpy(stationary,m,64);
    else if(!tp_project_prior(a,mid,m,stationary))return 0;
    if(slot>=37){
        if(!memcmp(moved?out:m,stationary,64))return 0;
        memcpy(out,m,192);
        memcpy(out,stationary,64);
        return 1;
    }
    float key[16],half[16];
    if(still)memcpy(key,m,64);
    else if(!tp_project_prior(a,b,m,key))return 0;
    const tp_observed *p=tp_hk_wheel_prior(prev,sheet,key,slot);
    int turning=p && !tp_camera_equal(p->m,key) && tp_half_pose(half,p->m,m);
    if(turning){
        for(unsigned j=3;j<16;j+=4)half[j]=stationary[j];
    }else memcpy(half,stationary,64);
    if(!memcmp(moved?out:m,half,64))return 0;
    const int link=tp_pose_links[now->count-1];
    if(!moved || !turning || link<=0 || (unsigned)link>prev->count ||
       !tp_camera_equal(prev->entries[link-1].m,p->m))
        memcpy(out+16,m+16,128);
    memcpy(out,half,64);
    return 1;
}
