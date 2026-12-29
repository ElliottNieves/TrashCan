#pragma once
/* During the steep return from a spill the Stage 3 camera turns up to
 * 22 degrees in one tick. Camera motion alone can travel farther than
 * the rigid matcher allows even for stationary geometry. For this short
 * sweep, use the verified common view on the display copy. Do not widen
 * the nearest-object search or consume a neighbour as an old pose. */
static int tp_return_camera;
typedef struct {
    int state;
    float mid[16],k,bias;
} tp_pan_view;
static tp_pan_view tp_pan;
static int tp_pan_basis(const float *a){
    return a[1]==0.f && a[13]<-.25f && a[13]>-1.f &&
           a[15]>14.f && a[15]<42.f &&
           fabsf(tp_row_dot(a,a)-9.824f)<.02f &&
           fabsf(tp_row_dot(a+4,a+4)-31.05338f)<.02f &&
           fabsf(tp_row_dot(a+12,a+12)-1.f)<.00001f;
}
static int tp_pan_prepare(tp_pan_view *v,const tp_pose_set *now,const tp_pose_set *prev){
    if(!now->count || prev->count<2 || tp_world_stage(now)!=0x0013e900 ||
       tp_world_stage(prev)!=0x0013e900)return 0;
    const tp_observed *old=prev->entries;
    const float *a=now->entries[0].m,*b=old[0].m;
    if(old[1].shader!=old[0].shader || old[1].tex!=old[0].tex ||
       old[1].depth!=old[0].depth || memcmp(old[1].m,b,64) ||
       !tp_pan_basis(a) || !tp_pan_basis(b) || !(a[13]>b[13]))return 0;
    double trace=0.;
    for(int j=0;j<3;j++)
        trace+=tp_row_dot(a+4*j,b+4*j)/tp_row_dot(a+4*j,a+4*j);
    /* 9.5 to 27 degrees. The camera is pitching back up, without a
     * change in perspective. Reject cuts, repeated views and the usual
     * small camera motions handled by the object pose path. */
    if(!(trace>2.782f && trace<2.9726f && tp_distance(b,a)<54.f))return 0;
    float test[16];
    if(!tp_project_prior(a,b,a,test) || !tp_camera_equal(b,test) ||
       !tp_half_pose(v->mid,b,a))return 0;
    v->k=tp_row_dot(a+8,a+12)/tp_row_dot(a+12,a+12);
    v->bias=a[11]-v->k*a[15];
    if(!(fabsf(v->k-1.055f)<.002f && fabsf(v->bias+16.44f)<.1f &&
         fabsf((b[11]-v->k*b[15])-v->bias)<.0001f))return 0;
    return 1;
}
static int tp_pan_pose(const tp_pan_view *v,const float *a,u32 depth,const float *m,float *out){
    if(depth && depth!=0x08d39000 && depth!=0x06a59000)return 0;
    if(!memcmp(a,m,64))memcpy(out,v->mid,64);
    else{
        if(!depth)return 0;
        /* The perspective camera's Z and W rows retain a known affine
         * relation after composition with an object's model matrix.
         * Excludes the HUD, shadow/light projection and other cameras. */
        for(unsigned j=0;j<4;j++)
            if(!(fabsf(m[8+j]-v->k*m[12+j]-(j==3?v->bias:0.f))<.0002f))return 0;
        for(int j=0;j<16;j++)if(!(fabsf(m[j])<100000.f))return 0;
        if(!tp_project_prior(a,v->mid,m,out))return 0;
    }
    memcpy(out+16,m+16,128);
    return 1;
}
static inline int tp_return_pose(u32 depth,const float *m,float *out){
    if(tp_pan.state<0 || !tp_return_camera || tp_identity || !tp_world_match)return 0;
    const tp_pose_set *now=tp_history+tp_history_index;
    if(!tp_pan.state){
        if(!now->count)return 0;
        tp_pan.state=tp_pan_prepare(&tp_pan,now,tp_history+1-tp_history_index)?1:-1;
        if(tp_pan.state<0)return 0;
        if(tp_pose_log)fprintf(stderr,"[tp-camera-return] frame=%u\n",tp_history_frame);
    }
    return tp_pan_pose(&tp_pan,now->entries[0].m,depth,m,out);
}
