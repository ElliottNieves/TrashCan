#pragma once
// Track each printed part by its actual atlas rectangle. Rotated strips and
// batched digit quads can have different local pivots on the same panel.
typedef struct {
    uint64_t shader;
    uint32_t tex,format;
    int used;
    tp_label_vertex v[4];
} tp_swing_part;
typedef struct {
    unsigned count,frame;
    tp_swing_part parts[192];
} tp_swing_set;

static inline int tp_swing_half(unsigned frame,unsigned scene,uint64_t shader,tp_overlay_draw d,
                                const void *src,void *dst){
    static tp_swing_set sets[2];
    tp_swing_set *cur=sets+scene,*prev=sets+(scene^1);
    if(cur->frame!=frame){cur->frame=frame;cur->count=0;}
    if(!d.tex || d.count%4 || d.count>192 ||
       !(d.height==32 || d.height==128 || (d.width==d.height && d.width>=16) || (d.height==64 && d.width==256)))return 0;
    int copied=0;
    for(unsigned first=0;first<d.count && cur->count<192;first+=4){
        const tp_label_vertex *v=(const tp_label_vertex*)src+first;
        int valid=1;
        for(unsigned k=0;k<4;k++){
            if(!(fabsf(v[k].p[0])<3 && fabsf(v[k].p[1])<3 && v[k].p[2]==0 &&
                 v[k].p[3]==1 && v[k].color[3]>=0 && v[k].color[3]<=1.001f &&
                 v[k].color[3]==v[0].color[3]))valid=0;
        }
        if(!valid)continue;
        float dx=(v[1].p[0]-v[0].p[0])*480,dy=(v[1].p[1]-v[0].p[1])*270;
        float ex=(v[2].p[0]-v[0].p[0])*480,ey=(v[2].p[1]-v[0].p[1])*270;
        if(fabsf(dx*ey-dy*ex)<16)continue;
        tp_swing_part *part=&cur->parts[cur->count++];
        part->tex=d.tex;part->format=d.format;part->shader=shader;part->used=0;
        memcpy(part->v,v,sizeof part->v);
        if(frame-prev->frame<1 || frame-prev->frame>2)continue;
        tp_swing_part *best=NULL;
        float distance=150.f*150.f,second=1.e10f;
        for(unsigned j=0;j<prev->count;j++){
            tp_swing_part *p=prev->parts+j;
            if(p->tex!=d.tex || p->format!=d.format || p->shader!=shader)continue;
            float maxMove=0;
            for(int k=0;k<4;k++){
                if(memcmp(p->v[k].uv,v[k].uv,8) || memcmp(p->v[k].color,v[k].color,12) ||
                   fabsf(p->v[k].color[3]-v[k].color[3])>.26f){maxMove=1.e10f;break;}
                maxMove=fmaxf(maxMove,tp_ui_movement(p->v+k,v+k));
            }
            if(maxMove<distance){second=distance;distance=maxMove;best=p;}
            else if(maxMove<second)second=maxMove;
        }
        if(!best || best->used || second<distance*1.1f+1)continue;
        best->used=1;
        const tp_label_vertex *old=best->v;
        if(!distance && old->color[3]==v->color[3])continue;
        float ax=(old[1].p[0]-old[0].p[0])*480,ay=(old[1].p[1]-old[0].p[1])*270;
        float len=sqrtf((ax*ax+ay*ay)*(dx*dx+dy*dy));
        if(!(len>0 && ax*dx+ay*dy>.90f*len))continue;
        // Cancel the cosine shrink of a linear chord around the centre.
        float scale=sqrtf(2*len/(len+ax*dx+ay*dy));
        if(!copied){memcpy(dst,src,d.count*sizeof(*v));copied=1;}
        tp_label_vertex *out=(tp_label_vertex*)dst+first;
        for(int c=0;c<2;c++){
            float center=0;
            for(int k=0;k<4;k++)center+=(old[k].p[c]+v[k].p[c])*.125f;
            for(int k=0;k<4;k++)out[k].p[c]=center+scale*((old[k].p[c]+v[k].p[c])*.5f-center);
        }
        for(int k=0;k<4;k++)out[k].color[3]=(old[k].color[3]+v[k].color[3])*.5f;
    }
    return copied;
}

// Independent of texture addresses. Only a flat neutral veil with all four
// clip-space corners can contribute. Never average changing scene pixels.
static inline int tp_veil_half(unsigned frame,unsigned scene,uint64_t shader,unsigned stride,
                                unsigned count,const void *src,void *dst){
    typedef struct { unsigned frame,scene; uint64_t shader; float tone,alpha; } veil;
    static veil history[16];
    const float *v=(const float*)src;
    unsigned corners=0;
    if(!(v[4]>=0 && v[4]<=1 && v[5]==v[4] && v[6]==v[4] && v[7]>=0 && v[7]<=1))return 0;
    for(unsigned k=0;k<count;k++){
        const float *p=v+k*(stride/4);
        if(!(fabsf(fabsf(p[0])-1)<.006f && fabsf(fabsf(p[1])-1)<.006f &&
             p[3]==1 && !memcmp(p+4,v+4,16)))return 0;
        corners|=1u<<((p[0]>0)+2*(p[1]>0));
    }
    if(corners!=15)return 0;
    veil *slot=&history[((shader^(shader>>32))&7)*2+(v[4]>.5f)],old=*slot;
    *slot=(veil){frame,scene,shader,v[4],v[7]};
    if(old.shader!=shader || scene==old.scene || frame-old.frame>2 || !old.frame ||
       fabsf(old.alpha-v[7])>.35f || fabsf(old.tone-v[4])>.25f ||
       (old.tone==v[4] && old.alpha==v[7]))return 0;
    memcpy(dst,src,stride*count);
    for(unsigned k=0;k<count;k++){
        float *p=(float*)dst+k*(stride/4);
        p[4]=p[5]=p[6]=.5f*(old.tone+v[4]);p[7]=.5f*(old.alpha+v[7]);
    }
    return 1;
}

// The untextured single-constant program returns fp_constants[0] verbatim.
// Only smooth a neutral full-screen draw. A same-material rectangle behind a
// single prompt is not a second full-screen fade.
static inline int tp_solid_half(unsigned frame,unsigned scene,unsigned program,const void *src,
                                unsigned count,unsigned stride,const void *constants,
                                const void *alpha,void *dst){
    typedef struct { unsigned frame,scene; float value[4]; } sample;
    static sample state[2];
    float c[4];memcpy(c,constants,16);
    if(!(c[0]==c[1] && c[1]==c[2] && c[0]>=0 && c[0]<=1 && c[3]>=0 && c[3]<=1))return 0;
    unsigned mask=0;
    for(unsigned i=0;i<count;i++){
        const float *v=(const float*)((const uint8_t*)src+i*stride);
        if(!(fabsf(fabsf(v[0])-1.f)<.006f && fabsf(fabsf(v[1])-1.f)<.006f))return 0;
        mask|=1u<<((v[0]>0)+2*(v[1]>0));
    }
    if(mask!=15)return 0;
    sample *last=&state[program],old=*last;
    last->frame=frame;last->scene=scene;memcpy(last->value,c,16);
    if(!old.frame || old.scene==scene || frame-old.frame>2 || !memcmp(old.value,c,16) ||
       fabsf(old.value[0]-c[0])>.25f || fabsf(old.value[3]-c[3])>.35f)return 0;
    for(unsigned i=0;i<4;i++)c[i]=(c[i]+old.value[i])*.5f;
    memcpy(dst,c,16);
    memset((uint8_t*)dst+16,0,16);
    memcpy((uint8_t*)dst+16,alpha,4);
    return 1;
}

// Some strips arrive as two expanded triangles. Keep their original
// winding and duplicate references when writing a new display pose.
static inline int tp_swing_expanded(unsigned frame,unsigned scene,uint64_t shader,tp_overlay_draw d,
                                     const void *src,void *dst){
    const tp_label_vertex *v=(const tp_label_vertex*)src;
    tp_label_vertex in[4],mid[4];
    unsigned indices[6],count=0;
    for(unsigned i=0;i<6;i++){
        unsigned j=0;
        while(j<count && memcmp(in+j,v+i,sizeof(*v)))j++;
        if(j==count){
            if(count==4)return 0;
            in[count++]=v[i];
        }
        indices[i]=j;
    }
    d.count=4;
    if(count!=4 || !tp_swing_half(frame,scene,shader,d,in,mid))return 0;
    for(unsigned i=0;i<6;i++)((tp_label_vertex*)dst)[i]=mid[indices[i]];
    return 1;
}
