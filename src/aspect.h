#pragma once
// The guest retains the original matrices, clip dimensions and timings. Scale
// post-transform clip X or Y *before* the rasteriser clips the primitives.
// For a wide frame retain the game's vertical FOV. For taller frames keep
// the full horizontal FOV so the player can still see both sides of the bin.
// The disc has open-backed props outside 16:9. Keep the experimental
// projection available only to isolated replays for mesh repair work.
#include <stdlib.h>
#include <string.h>
static inline int tp_expand_probe(void){
    const char *option=getenv("TP_EXPAND_CAMERA");
    return option && !strcmp(option,"1") && getenv("TP_GRID_BENCH") && !getenv("TP_INTERACTIVE");
}
typedef struct { float x,y; int active; } tp_screen_shape;
static tp_screen_shape tp_screen={1,1,0};
static inline void tp_set_shape(unsigned w,unsigned h){
    tp_screen.x=tp_screen.y=1;
    tp_screen.active=w*9!=h*16 && w && h && tp_expand_probe();
    if(!tp_screen.active)return;
    if(w*9>h*16)tp_screen.x=(16.f*h)/(9.f*w);
    else tp_screen.y=(9.f*w)/(16.f*h);
    fprintf(stderr,"[tp-view] output=%ux%u clip=%.6f,%.6f\n",w,h,tp_screen.x,tp_screen.y);
}
static inline void tp_screen_transform(float *xf){
    xf[0]*=tp_screen.x;xf[4]*=tp_screen.x;
    xf[1]*=tp_screen.y;xf[5]*=tp_screen.y;
}
