#pragma once
/* Strict UV motion must reject every previous draw first. A fast
 * downward contact can use a nearby rigid component. A rebound with
 * more disocclusion requires an independent shape observation. */
static int tp_legacy_phone_contact;
static void tp_sign_cross(float *out,const float *x,const float *y);
static int tp_sign_axes(float axes[3][3],const float *centre,const float *p,const float *q);
static inline float tp_contact_d2(const float *a,const float *b){
    float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];
    return x*x+y*y+z*z;
}
static int tp_contact_fit(const tp_sack_draw *now,const float **old,unsigned missing,float *prior,int shape){
    const tp_sack_vertex *v=now->vertices;
    const float *point=v[missing].p;
    float radius=shape?.49f:.0036f;
    int seed=-1;
    for(unsigned j=0;j<now->count;j++)if(old[j]){
        float d=tp_contact_d2(point,v[j].p);
        if(d<radius){radius=d;seed=(int)j;}
    }
    if(seed<0)return 0;
    const float *a=v[seed].p,*b=old[seed];
    /* Span a rigid triangle with a directly paired vertex as origin.
     * Requiring all three distances excludes points moving independently. */
    int p=-1,q=-1;
    float leg=.01f;
    for(unsigned j=0;j<now->count;j++)if(old[j]){
        float d=tp_contact_d2(a,v[j].p);
        if(d>leg && d<.36f && fabsf(d-tp_contact_d2(b,old[j]))<.00001f){
            leg=d;p=(int)j;
        }
    }
    if(p<0)return 0;
    float best=.0001f,dir[3];
    for(int k=0;k<3;k++)dir[k]=v[p].p[k]-a[k];
    for(unsigned j=0;j<now->count;j++)if(old[j]){
        float d=tp_contact_d2(a,v[j].p);
        if(d>.36f || fabsf(d-tp_contact_d2(b,old[j]))>=.00001f ||
           fabsf(tp_contact_d2(v[p].p,v[j].p)-tp_contact_d2(old[p],old[j]))>=.00001f)continue;
        float leg2[3],cross[3];
        for(int k=0;k<3;k++)leg2[k]=v[j].p[k]-a[k];
        tp_sign_cross(cross,dir,leg2);
        float area=tp_row_dot(cross,cross);
        if(area>best){best=area;q=(int)j;}
    }
    if(q<0)return 0;
    float A[3][3],B[3][3],R[3][3]={0};
    if(!tp_sign_axes(A,a,v[p].p,v[q].p)||!tp_sign_axes(B,b,old[p],old[q]))return 0;
    for(int y=0;y<3;y++)for(int x=0;x<3;x++)
        for(int k=0;k<3;k++)R[y][x]+=B[k][y]*A[k][x];
    if(!(R[0][0]+R[1][1]+R[2][2]>2.4f))return 0;
    /* Check support beyond the fitted triangle, and require all closer
     * neighbors to agree so a cable or separate piece cannot win a tie. */
    unsigned good=0;
    int volume=0;
    for(unsigned j=0;j<now->count;j++)if(old[j] || j==missing){
        float d[3],pred[3];
        for(int k=0;k<3;k++)d[k]=v[j].p[k]-a[k];
        for(int k=0;k<3;k++)pred[k]=b[k]+tp_row_dot(R[k],d);
        if(j==missing){memcpy(prior,pred,12);continue;}
        if(shape && fabsf(tp_row_dot(A[2],d))>.025f)volume=1;
        if(tp_contact_d2(pred,old[j])<.00000004f)good++;
        else if(shape || tp_contact_d2(point,v[j].p)<4.f*radius+.0004f)return 0;
    }
    if(shape)return volume && good>=44 && good*4>=now->count;
    return good>=24 && good*3>=now->count;
}
/* A more distant vertex needs a measured distance to each potential
 * control in the reference shape. Include only directly observed
 * adjacent-frame pairs. Every selected control must agree on the
 * same transform, including at least one outside the triangle plane. */
static int tp_contact_shape_fit(const tp_sack_draw *now,const float **old,unsigned missing,float *prior){
    const tp_sack_vertex *v=now->vertices,*m=tp_phone_shape_find(v+missing);
    if(!m)return 0;
    const float *rigid[TP_SACK_VERTICES];
    for(unsigned j=0;j<now->count;j++){
        rigid[j]=NULL;
        if(!old[j])continue;
        const tp_sack_vertex *a=tp_phone_shape_find(v+j);
        if(!a)continue;
        float d2=tp_contact_d2(v[missing].p,v[j].p);
        if(fabsf(d2-tp_contact_d2(m->p,a->p))<.00001f)rigid[j]=old[j];
    }
    return tp_contact_fit(now,rigid,missing,prior,1);
}
static __declspec(noinline) int tp_contact_compare(const tp_sack_draw *now,const tp_sack_draw *prev,
                                                  tp_sack_step *step,int shape){
    if(shape && (!tp_phone_shape_enabled || !tp_phone_shape_ready))return 0;
    unsigned min_tenths=shape?8u:9u;
    float limit=shape?.81f:1.44f;
    if(now->count<64 || prev->count<64 || now->aliases || prev->aliases ||
       now->count*10<prev->count*min_tenths || prev->count*10<now->count*min_tenths)return 0;
    const float *old[TP_SACK_VERTICES];
    unsigned n=now->count;
    int fast=0;
    step->pairs=0;
    memset(step->mean,0,sizeof(step->mean));
    for(unsigned i=0;i<n;i++){
        const tp_sack_vertex *v=now->vertices+i,*p=tp_sack_find(prev,v);
        old[i]=p?p->p:NULL;
        if(!p)continue;
        float d2=tp_contact_d2(v->p,p->p);
        if(!(d2<limit))return 0;
        if(d2>=(shape?.0225f:.16f))fast=1;
        step->pairs++;
    }
    /* This second chance concerns partial visibility, not changes of
     * topology or arbitrary rapid movement across the screen. */
    if(!fast || step->pairs==n || step->pairs*10<n*min_tenths || step->pairs*10<prev->count*min_tenths)return 0;
    for(unsigned i=0;i<n;i++){
        const float *p=old[i],*v=now->vertices[i].p;
        float predicted[3];
        if(!p){
            if(shape){
                if(!tp_contact_shape_fit(now,old,i,predicted))return 0;
            }else if(!tp_contact_fit(now,old,i,predicted,0))return 0;
            p=predicted;
            if(!(tp_contact_d2(v,p)<limit))return 0;
        }
        for(int k=0;k<3;k++){
            float d=.5f*(p[k]-v[k]);
            step->mean[k]+=d;
            step->delta[i][k]=d;
        }
    }
    for(int k=0;k<3;k++)step->mean[k]/=n;
    if(shape){
        for(int k=0;k<3;k++)if(!(fabsf(step->mean[k])<.15f))return 0;
    }else if(!(fabsf(step->mean[0])<.05f && fabsf(step->mean[2])<.05f &&
               step->mean[1]>.07f && step->mean[1]<.50f))return 0;
    for(unsigned i=0;i<n;i++)if(!(tp_contact_d2(step->mean,step->delta[i])<.10f))return 0;
    return 1;
}

