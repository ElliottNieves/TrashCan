#pragma once
extern int tp_menu_spare(unsigned mib);

// The renderer calls both staging passes on the same command list. Poll
// once per 90 source frames while browsing, never per item. If Windows
// withdraws budget, leave space for the entire speculative set (128 MiB
// of cards and up to three 64 MiB sheets) before staging anything again.
static int tp_menu_can_keep(u32 frame){
    static u32 checked;
    static int pressure;
    if(frame<250){checked=0;pressure=0;return 1;}
    if(!checked || frame-checked>=90u){
        checked=frame;
        pressure=!tp_menu_spare(pressure?1408:1024);
    }
    return !pressure;
}
