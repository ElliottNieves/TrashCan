#pragma once

// Keep the authored 960 x 540 picture intact. Fit once in client pixels,
// since Windows stretches the swap buffer to the window after presentation.
// The scene, HUD, settings overlay and pointer mapping share this rectangle.
struct GameCanvas {float clientW,clientH,left,top,w,h;};
static constexpr GameCanvas fitGameCanvas(float cw,float ch){
    const float w=cw*9>ch*16 ? ch*16/9 : cw;
    const float h=cw*9<ch*16 ? cw*9/16 : ch;
    return {cw,ch,(cw-w)*.5f,(ch-h)*.5f,w,h};
}

static_assert(fitGameCanvas(3840,2160).w==3840 && fitGameCanvas(3840,2160).h==2160);
static_assert(fitGameCanvas(3440,1440).left==440 && fitGameCanvas(3440,1440).w==2560);
static_assert(fitGameCanvas(1024,768).top==96 && fitGameCanvas(1024,768).h==576);
static_assert(fitGameCanvas(1920,1200).top==60 && fitGameCanvas(1920,1200).h==1080);
