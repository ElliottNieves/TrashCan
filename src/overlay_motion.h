#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

/* The 4cd03eaa vertex program passes v0.xyz through, copies v3.rgba and
 * flips v8.y. Its only shader constant is the fixed UV inversion. Match
 * the actual drawing commands, not stage-specific texture addresses. */
typedef struct { float p[4], color[4], uv[4]; } tp_label_vertex;
typedef struct {
    uint32_t tex,width,height,count,format;
} tp_overlay_draw;

enum {
    TP_UI_NONE, TP_UI_BONUS, TP_UI_CHAIN, TP_UI_DIGIT, TP_UI_WARNING,
    TP_UI_POINTER, TP_UI_RING, TP_UI_INFO, TP_UI_MENU, TP_UI_STAGE, TP_UI_PENALTY,
    TP_UI_BURST, TP_UI_BOSS, TP_UI_PROMPT, TP_UI_RESULT, TP_UI_COUNT
};
#define TP_UI_DRAWS 64
#define TP_UI_VERTICES 1024
typedef struct {
    tp_overlay_draw draw;
    int kind,used;
    unsigned start;
} tp_ui_record;
typedef struct {
    tp_ui_record records[TP_UI_DRAWS];
    tp_label_vertex vertices[TP_UI_VERTICES];
    unsigned count,used,overflow;
} tp_ui_set;
typedef struct {
    tp_ui_set sets[2];
    unsigned index,frame,request,scene;
} tp_label_history;

static inline int tp_ui_label_shape(const tp_overlay_draw *d,const tp_label_vertex *v) {
    const unsigned w=d->width,h=d->height;
    if(!((h==32 && (w==128 || w==256)) || (w==64 && h==64)))return 0;
    const float x=v[0].p[0],y=v[0].p[1],a=v[0].color[3];
    if(!(fabsf(x)<1.5f && fabsf(y)<1.5f && a>=-.0625f && a<=1.5f))return 0;
    const float dx=w/640.f,dy=w==64?.1f:24.f/270.f;
    for(unsigned k=0;k<4;k++){
        float u=(float)(k&1),t=(float)(k>>1);
        if(v[k].p[2]!=0 || v[k].p[3]!=1 || v[k].uv[0]!=u || v[k].uv[1]!=t ||
           v[k].color[0]!=1 || v[k].color[1]!=1 || v[k].color[2]!=1 || v[k].color[3]!=a ||
           !(fabsf(v[k].p[0]-x-u*dx)<.00001f && fabsf(v[k].p[1]-y-t*dy)<.00001f))return 0;
    }
    if(w==64)return TP_UI_DIGIT;
    return w==128 ? TP_UI_BONUS : TP_UI_CHAIN;
}

static inline int tp_ui_label_continuous(int kind,const tp_label_vertex *old,const tp_label_vertex *v) {
    float a=old->color[3],b=v->color[3],delta=b-a;
    float x=(v->p[0]-old->p[0])*480.f, y=(v->p[1]-old->p[1])*270.f;
    // Good, Great and Excellent follow the same rise and overshoot curve.
    if(kind!=TP_UI_DIGIT && x==0 && y>0 && y<=12.f &&
       (delta==.125f || delta==-.0625f || (a==.875f && b==1.5f)))return 1;
    if(kind==TP_UI_BONUS)return 0;
    // An item caption uses the same 256x32 geometry as a chain. Its
    // ramp takes 16 ticks, followed by a 60 tick fade.
    if(kind==TP_UI_CHAIN && (delta==.0625f || fabsf(delta+1.f/60.f)<.00001f))
        return x*x+y*y<=12.f*12.f;
    // Only the 30-tick fade to the lower left travels faster than
    // 24 native pixels/tick (Stage 4 captured up to 29.51).
    if(fabsf(delta+1.f/30.f)<.00001f)
        return x*x+y*y<=24.f*24.f || (x<0 && y<0 && x*x+y*y<=36.f*36.f);
    return ((a==1 && b==1) || delta==.125f) && x*x+y*y<=24.f*24.f;
}

static inline int tp_ui_near(float x,float y) {return fabsf(x-y)<.00001f;}
static inline int tp_ui_rectangle(const tp_label_vertex *v,float w,float h) {
    for(unsigned i=0;i<4;i++){
        if(!tp_ui_near(v[i].p[0],v[0].p[0]+(i&1)*w/480.f) ||
           !tp_ui_near(v[i].p[1],v[0].p[1]+(i>>1)*h/270.f))return 0;
    }
    return 1;
}

static inline int tp_ui_shape(const tp_overlay_draw *d,const tp_label_vertex *v) {
    const unsigned w=d->width,h=d->height,n=d->count;
    if(!d->tex || (n!=4 && n!=130 && n!=256))return 0;
    if(d->format==0x87 && n==4){
        int label=tp_ui_label_shape(d,v);
        if(label)return label;
    }
    if(w==1024 && h==32 && d->format==0x87 && n==4){
        // The two boss warnings are a repeating texture sliding in
        // opposite directions across a full-width 35.1 px band.
        if(v[0].p[0]!=-1 || !tp_ui_rectangle(v,960,35.1f) ||
           !(fabsf(v[0].p[1])<1.5f && fabsf(v[0].uv[0])<64))return 0;
        for(unsigned i=0;i<4;i++){
            if(v[i].p[2]!=0 || v[i].p[3]!=1 || v[i].color[0]!=1 || v[i].color[1]!=1 ||
               v[i].color[2]!=1 || v[i].color[3]!=v[0].color[3] || v[i].uv[1]!=(i>>1) ||
               !tp_ui_near(v[i].uv[0],v[0].uv[0]+1.5f*(i&1)))return 0;
        }
        return v[0].color[3]>=-.001f && v[0].color[3]<=1.001f ? TP_UI_WARNING : 0;
    }
    // RES_TEX_S_RESULT/STAGE3Result is a BC1 title strip. Its motion can
    // contain both a slide and a scale change with constant opacity.
    const int result=d->format==0x86 && w==512 && h==128 && n==4;
    int menu=d->format==0x88 && w==512 && h==512 && n==4;
    int pointer=d->format==0x87 && w==8 && h==4 && (n==4 || n==130);
    int burst=d->format==0x87 && w==256 && h==256 && n==256;
    if(!result && !menu && (!pointer && !burst && (d->format!=0x87 || n!=4)))return 0;
    for(unsigned i=0;i<n;i++){
        const tp_label_vertex *p=v+i;
        float x=p->p[0],y=p->p[1],u=p->uv[0],t=p->uv[1],a=p->color[3];
        if(p->p[2]!=0 || p->p[3]!=1 ||
           p->color[0]!=1 || p->color[1]!=1 || p->color[2]!=1 ||
           !(a>=-.001f && a<=2.001f) ||
           (!(fabsf(x)<3.f && fabsf(y)<3.f) && !(burst && x==-1000 && y==-1000)))return 0;
        if(burst){
            if(u!=((i&3)==1 || (i&3)==2) || t!=((i&3)>=2) || a!=v[i&~3u].color[3])return 0;
        }else if(menu){
            // The same backing texture is drawn at three different rotations.
            if((u!=0 && u!=1) || (t!=0 && t!=1) || a!=v[0].color[3])return 0;
        }else if(pointer){
            if(u!=(i&1) || t!=(n==130?.5f:(float)(i>>1)) ||
               a!=(n==4 && i>=2?0:v[0].color[3]))return 0;
        }else if(u!=(i&1) || t!=(i>>1) || a!=v[0].color[3])return 0;
    }
    if(result){
        const float width=(v[1].p[0]-v[0].p[0])*480.f;
        const float height=(v[2].p[1]-v[0].p[1])*270.f;
        if(width<48 || width>1080 || height<12 || height>300 ||
           width<2*height || width>7*height || !tp_ui_rectangle(v,width,height))return 0;
        return TP_UI_RESULT;
    }
    if(menu && tp_ui_rectangle(v,288,288))return TP_UI_MENU;
    if(burst)return TP_UI_BURST;
    if(pointer){
        // Stroke thickness is 5.76 px on a 960 x 540 viewport. Exclude
        // degenerate or uninitialized strips even with identical UVs.
        for(unsigned i=0;i<n;i+=2){
            float x=(v[i].p[0]-v[i+1].p[0])*480.f,y=(v[i].p[1]-v[i+1].p[1])*270.f;
            if(!(fabsf(x*x+y*y-5.76f*5.76f)<.1f))return 0;
        }
        return n==130?TP_UI_RING:TP_UI_POINTER;
    }
    if(w==128 && h==128 && tp_ui_rectangle(v,96,96))return TP_UI_BOSS;
    if(w==256 && h==256 && tp_ui_rectangle(v,192,192))return TP_UI_INFO;
    if(w==1024 && h==128 && tp_ui_rectangle(v,768,96))return TP_UI_STAGE;
    // The three bottom-row command prompts share a 0.17-high strip
    // and have a separate fade from the scene they are drawn over.
    if(h==64 && (w==64 || w==128 || w==256) && tp_ui_near(v[0].p[1],-.9f) &&
       tp_ui_rectangle(v,45.9f*w/64,45.9f) && v[0].color[3]<=1)return TP_UI_PROMPT;
    if(w==256 && h==64){
        float width=(v[1].p[0]-v[0].p[0])*480.f;
        if(width>=190 && width<980 && tp_ui_rectangle(v,width,width*.25f))return TP_UI_PENALTY;
    }
    return 0;
}

static inline float tp_ui_movement(const tp_label_vertex *old,const tp_label_vertex *now) {
    float x=(now->p[0]-old->p[0])*480.f, y=(now->p[1]-old->p[1])*270.f;
    return x*x+y*y;
}
static inline int tp_ui_continuous(int kind,unsigned n,const tp_label_vertex *old,const tp_label_vertex *v){
    if(kind==TP_UI_BONUS || kind==TP_UI_CHAIN || kind==TP_UI_DIGIT)
        return tp_ui_label_continuous(kind,old,v);
    if(kind==TP_UI_BURST)return 1; // independent particles checked below
    float delta=v->color[3]-old->color[3];
    float limit=24;
    if(kind==TP_UI_WARNING){
        float step=v[0].uv[0]-old[0].uv[0];
        if(!tp_ui_near(fabsf(step),.008f) || fabsf(delta)>.1f ||
           tp_ui_movement(old,v)>20.f*20.f)return 0;
        // The original U coordinate is unbounded through wrap at 1.
        // Never match a reset or wrap the endpoints independently.
        return (old[0].uv[0]*step>=0.f && v[0].uv[0]*step>=0.f);
    }
    if(kind==TP_UI_BOSS){
        if(delta>0 || delta<-.11f)return 0;
    }else if(kind==TP_UI_INFO){
        if(!(delta==0 || delta==.0625f || tp_ui_near(delta,-1.f/60.f) || tp_ui_near(fabsf(delta),.1f)))return 0;
        limit=12;
    }else if(kind==TP_UI_POINTER || kind==TP_UI_RING){
        if(!(delta==0 || tp_ui_near(delta,1.f/45.f) || tp_ui_near(delta,-1.f/16.f) || tp_ui_near(fabsf(delta),.1f)))return 0;
        limit=60;
    }else if(kind==TP_UI_PENALTY){
        if(!tp_ui_near(delta,-1.f/30.f))return 0;
        limit=8;
    }else if(kind==TP_UI_STAGE || kind==TP_UI_RESULT){
        // Only consecutive title quads with identical mappings can match.
        // A cut, colour reset or entry from across the screen stays exact.
        if(fabsf(delta)>.251f)return 0;
        limit=60;
    }else if(kind==TP_UI_PROMPT){
        if(!tp_ui_near(fabsf(delta),.11f) &&
           !((v->color[3]==1 || v->color[3]==0) && tp_ui_near(fabsf(delta),.01f)))return 0;
        limit=0;
    }else if(kind==TP_UI_MENU){
        if(fabsf(delta)>.151f)return 0;
    }else return 0;
    for(unsigned i=0;i<n;i++){
        if(v[i].uv[0]!=old[i].uv[0] || v[i].uv[1]!=old[i].uv[1] ||
           tp_ui_movement(old+i,v+i)>limit*limit)return 0;
    }
    return 1;
}

// Each burst has 64 slots. A newly created or culled particle must keep
// its guest vertices. Interpolating its -1000 sentinel would erase it.
static inline int tp_ui_particle(const tp_label_vertex *old,const tp_label_vertex *v){
    if(!tp_ui_near(v->color[3]-old->color[3],-1.f/60.f))return 0;
    for(unsigned i=0;i<4;i++)
        if(v[i].p[0]==-1000 || old[i].p[0]==-1000 || tp_ui_movement(old+i,v+i)>14.f*14.f)return 0;
    return 1;
}

// The renderer flips the scene index only on a new set of draws. An
// intervening duplicate present can make the host frame advance by two,
// but the consecutive guest request and scene-index checks still apply.
static inline int tp_ui_pose(tp_label_history *history,unsigned frame,unsigned request,unsigned scene,
                              tp_overlay_draw draw,const void *src,void *dst){
    const tp_label_vertex *v=(const tp_label_vertex*)src;
    int kind=tp_ui_shape(&draw,v);
    if(!kind)return 0;
    if(frame!=history->frame || request!=history->request){
        tp_ui_set *last=&history->sets[history->index];
        if(last->overflow || request!=history->request+1 || scene==history->scene ||
           (frame!=history->frame+1 && frame!=history->frame+2))last->count=0;
        history->frame=frame; history->request=request; history->scene=scene;
        history->index^=1;
        tp_ui_set *cur=&history->sets[history->index];
        cur->count=cur->used=cur->overflow=0;
    }
    tp_ui_set *cur=&history->sets[history->index],*prev=&history->sets[1-history->index];
    if(cur->overflow || cur->count>=TP_UI_DRAWS || cur->used+draw.count>TP_UI_VERTICES){
        cur->overflow=1;
        return 0;
    }
    cur->records[cur->count++]=(tp_ui_record){draw,kind,0,cur->used};
    memcpy(cur->vertices+cur->used,src,draw.count*sizeof(*v));
    cur->used+=draw.count;
    tp_ui_record *match=NULL;
    for(unsigned i=0;i<prev->count;i++){
        tp_ui_record *p=&prev->records[i];
        if(p->kind!=kind || p->draw.tex!=draw.tex || p->draw.count!=draw.count ||
           p->draw.width!=draw.width || p->draw.height!=draw.height || p->draw.format!=draw.format ||
           !tp_ui_continuous(kind,draw.count,prev->vertices+p->start,v))continue;
        if(match || p->used)return 0;
        match=p;
    }
    if(!match)return 0;
    match->used=1;
    const tp_label_vertex *old=prev->vertices+match->start;
    tp_label_vertex *out=(tp_label_vertex*)dst;
    int changed=0;
    for(unsigned i=0;i<draw.count;i++){
        const tp_label_vertex *a=old+i,*b=v+i;
        if(kind==TP_UI_BURST && !(i&3) && !tp_ui_particle(a,b)){i+=3; continue;}
        int fade=(kind!=TP_UI_BONUS && kind!=TP_UI_CHAIN && kind!=TP_UI_DIGIT &&
                  a->color[3]!=b->color[3]);
        if(a->p[0]==b->p[0] && a->p[1]==b->p[1] && kind!=TP_UI_WARNING && !fade)continue;
        if(!changed)memcpy(dst,src,draw.count*sizeof(*v));
        changed=1;
        out[i].p[0]=(a->p[0]+b->p[0])*.5f;
        out[i].p[1]=(a->p[1]+b->p[1])*.5f;
        if(kind==TP_UI_WARNING)out[i].uv[0]=(a->uv[0]+b->uv[0])*.5f;
        if(fade)out[i].color[3]=(a->color[3]+b->color[3])*.5f;
    }
    return changed ? kind : 0;
}

#include "panel_motion.h"

// A long fade to white can submit steps 1,1,3,3,... or 2,3,3,5,... of
// a 90-step ramp. The menu also has a 20-step reveal from solid white.
// Match only their quantized ramps and stay within one original step.
// A true cut, change of direction or discontinuity releases the clock.
typedef struct {uint32_t frame,scene,raw,phase,length;} tp_white_clock;
static inline int tp_white_step(tp_white_clock *clock,unsigned frame,unsigned scene,
                                float c[8],int menu){
    tp_white_clock old=*clock;
    *clock=(tp_white_clock){0};
    if(c[0]!=1 || c[1]!=1 || c[2]!=1 || !(c[3]>0 && c[3]<=1) ||
       c[4]!=1.e-5f || c[5]!=0 || c[6]!=0 || c[7]!=0)return 0;
    if(c[3]==1){
        // A real opaque loading hold always wins, even across a cut.
        if(menu)*clock=(tp_white_clock){frame,scene,0,0,20};
        return 0;
    }
    int adjacent=old.length && old.scene!=scene &&
        (frame==old.frame+1 || frame==old.frame+2);
    const unsigned length=menu && adjacent && old.length==20 ? 20u : 90u;
    float at=length==20?(1.f-c[3])*20.f:c[3]*90.f;
    unsigned tick=(unsigned)(at+.5f);
    if(!tick || tick>=length || fabsf(at-(float)tick)>.001f)return 0;
    unsigned phase;
    if(adjacent && old.phase && old.length==length){
        if(tick<old.raw || tick>old.raw+2 || tick>old.phase+2)return 0;
        // A prolonged hold must neither walk forward nor pulse backwards.
        phase=old.phase+(tick>=old.phase);
        if(phase>=length || phase>tick+1)return 0;
    }else{
        if(tick>2)return 0;
        phase=1;
    }
    *clock=(tp_white_clock){frame,scene,tick,phase,length};
    if(phase==tick)return 0;
    // If the short reveal began at step two, taper the correction out
    // before the last translucent draw. The next scene has no overlay.
    if(length==20 && tick>phase)c[3]=1.f-(float)phase/19.f;
    else c[3]=length==20?1.f-(float)phase/20.f:(float)phase/90.f;
    return 1;
}

// Interpolate between the display copies. Opaque loading holds, other
// overlays, the guest's constants and its transition timing stay intact.
typedef struct {
    uint32_t frame,request,scene;
    float opacity,step;
} tp_fade_history;

static inline int tp_fade_half(tp_fade_history *last,unsigned frame,unsigned request,unsigned scene,
                               const void *constants,const void *alpha,void *dst){
    float c[8];
    memcpy(c,constants,sizeof c);
    if((c[0]!=1 && c[0]!=0) || c[1]!=c[0] || c[2]!=c[0] || !(c[3]>=0 && c[3]<=1) ||
       c[4]!=1e-5f || c[5]!=0 || c[6]!=0 || c[7]!=0){
        last->frame=0;
        last->step=0;
        return 0;
    }
    tp_fade_history old=*last;
    *last=(tp_fade_history){frame,request,scene,c[3],0.f};
    if(!old.frame || old.scene==scene ||
       (old.frame+1!=frame && old.frame+2!=frame))return 0;
    const float delta=c[3]-old.opacity;
    // Different transitions use different lengths, and some steps are
    // rounded or shortened at the endpoints. Reject a jump or a hold.
    if(!(fabsf(delta)>1.e-6f && fabsf(delta)<=.33334f))return 0;
    const unsigned gap=request-old.request;
    if(gap!=1){
        // Even adjacent draws need a confirmed ramp if a request was
        // skipped. A rejected same-scene draw must not seed a new pair.
        // The PPU counter can advance during command delivery. Bridge
        // one early/late read only inside an established, consistent ramp.
        if(gap>2 || old.step*delta<=0.f ||
           fabsf(delta-old.step)>.004f+.25f*fabsf(old.step))return 0;
    }
    last->step=delta;
    c[3]=(old.opacity+c[3])*.5f;
    memcpy(dst,c,sizeof c);
    memset((uint8_t*)dst+sizeof c,0,16);
    memcpy((uint8_t*)dst+sizeof c,alpha,4);
    return 1;
}

// The amber 3D display has static geometry. Its shader advances the
// outgoing and incoming text layers by fp[0].z and fp[3].z respectively.
// A new draw gets its own copy of the constants. Preserve all lighting,
// texture bindings and the original alpha reference byte-for-byte.
typedef struct {
    uint32_t frame,request,scene,base,outgoing,incoming;
    float phase;
} tp_panel_history;

static inline int tp_panel_half(tp_panel_history *last,unsigned frame,unsigned request,unsigned scene,
                                uint32_t base,uint32_t outgoing,uint32_t incoming,const void *constants,
                                const void *alpha,void *dst){
    float c[20];
    memcpy(c,constants,sizeof(c));
    if(!base || !outgoing || !incoming || c[0]!=8 || c[1]!=300 || c[2]!=c[14] ||
       c[12]!=8 || c[13]!=300 || c[19]!=-1 || !(c[2]>=0 && c[2]<=1)){
        last->base=0;
        return 0;
    }
    tp_panel_history old=*last;
    *last=(tp_panel_history){frame,request,scene,base,outgoing,incoming,c[2]};
    if(old.base!=base || old.request+1!=request || old.scene==scene ||
       (old.frame+1!=frame && old.frame+2!=frame))return 0;
    // At rest the guest may bind the visible layer to both slots and
    // supply the hidden layer only on the first scroll tick. It can also
    // start the next scroll directly after the previous one completed.
    // In either case require the exact last visible layer as our start.
    if(old.outgoing!=outgoing || old.incoming!=incoming){
        if(outgoing==incoming || old.incoming!=outgoing ||
           !((old.phase==0 && old.outgoing==old.incoming) || old.phase==1))return 0;
        old.phase=0;
    }
    float delta=c[2]-old.phase;
    // The measured steps are .06 and .12, clipped to 1 on completion.
    if(!(tp_ui_near(delta,.06f) || tp_ui_near(delta,.12f) ||
         (c[2]==1 && (tp_ui_near(delta,.04f) || tp_ui_near(delta,.10f)))))return 0;
    float mid=(c[2]+old.phase)*.5f;
    uint8_t *out=(uint8_t*)dst;
    memcpy(out,constants,27*16);
    memcpy(out+2*sizeof(float),&mid,sizeof(mid));
    memcpy(out+14*sizeof(float),&mid,sizeof(mid));
    memset(out+27*16,0,16);
    memcpy(out+27*16,alpha,4);
    return 1;
}

