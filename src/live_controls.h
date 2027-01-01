#pragma once
#include <windows.h>
#include <Xinput.h>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cwchar>
#include <cstring>
namespace tp_controls {
struct Action { const wchar_t *label,*button;int bit,guest,key; };
constexpr Action layout[]={
#define TP_BIND(label,button,bit,guest,key) {L##label,L##button,bit,guest,key},
#include "control_layout.inc"
#undef TP_BIND
};
static_assert(sizeof(layout)/sizeof(*layout)==16);
// Bindings store positions after the optional pair swap.
enum Style { PlayStation, Xbox, Nintendo };
constexpr const wchar_t *styles[]={L"PlayStation",L"Xbox",L"Nintendo"};
inline const wchar_t *name(int style,int button){
    static constexpr const wchar_t *switchNames[]={L"A",L"B",L"X",L"Y",L"L",L"R",L"ZL",L"ZR",
        L"D-pad up",L"D-pad down",L"D-pad left",L"D-pad right",L"Left stick",L"Right stick",L"+",L"\u2212"};
    return style==Nintendo?switchNames[button]:style==Xbox?layout[button].button:layout[button].label;
}
// Glyph files are ordered A/B/X/Y. Hardware input uses positions.
inline int glyph(int style,bool swap,int button){
    return button<4 && ((style==Nintendo)!=swap) ? (button^1) : button;
}
inline WORD canonical(bool swap,WORD bits){
    if(!swap)return bits;
    return WORD((bits&0xfff)|((bits&0x5000)<<1)|((bits&0xa000)>>1));
}
inline bool allowed(int v,bool menu){
    if(v==VK_F8 || v==VK_F11)return false;
    if((v>=VK_F1&&v<=VK_F12)||(v>='A'&&v<='Z')||v==VK_INSERT||v==VK_HOME||v==VK_END||
       v==VK_PRIOR||v==VK_NEXT||v==VK_DELETE)return true;
    return !menu && ((v>='0'&&v<='9') || (v>=VK_LEFT && v<=VK_DOWN) ||
        v==VK_RETURN || v==VK_TAB || v==VK_SPACE || v==VK_BACK || (v>=VK_NUMPAD0 && v<=VK_NUMPAD9));
}
inline void keyName(int v,wchar_t (&text)[24]){
    if(v>=VK_F1&&v<=VK_F12)swprintf_s(text,L"F%d",v-VK_F1+1);
    else if((v>='A'&&v<='Z')||(v>='0'&&v<='9'))swprintf_s(text,L"%c",v);
    else if(!GetKeyNameTextW(LONG(MapVirtualKeyW(v,MAPVK_VK_TO_VSC)<<16)|
            (v>=VK_PRIOR && v<=VK_DELETE?1<<24:0),text,24))swprintf_s(text,L"Key %d",v);
}
inline int envInt(const char *name,int low,int high,int fallback){
    auto p=std::getenv(name);if(!p)return fallback;
    char *end=nullptr;long n=std::strtol(p,&end,10);
    return end!=p && !*end && n>=low && n<=high?int(n):fallback;
}
inline uint64_t identity(){
    uint64_t v=0;
    for(int i=0;i<16;++i)v|=uint64_t(i)<<(4*i);
    return v;
}
inline int at(uint64_t map,int i){return int(map>>(4*i))&15;}
inline uint64_t exchange(uint64_t map,int action,int physical){
    const int old=at(map,action);
    for(int i=0;i<16;i++)if(at(map,i)==physical){
        uint64_t diff=old^physical;
        return map^(diff<<(4*i))^(diff<<(4*action));
    }
    return map;
}
inline WORD buttons(const XINPUT_GAMEPAD &g){
    return WORD((g.wButtons&0xf3ff)|(g.bLeftTrigger>30?0x400:0)|(g.bRightTrigger>30?0x800:0));
}
// Remap before libpad builds pressure values. Preserve the complete analogue
// trigger range when a trigger drives a trigger and all four stick axes.
inline void apply(XINPUT_GAMEPAD &g,uint64_t map){
    if(map==0xfedcba9876543210ull)return;
    WORD raw=buttons(g),out=0;
    BYTE l=0,r=0;
    for(int i=0;i<16;++i){
        int src=layout[at(map,i)].bit,dst=layout[i].bit;
        bool on=(raw&(1u<<src))!=0;
        if(dst==10||dst==11){
            BYTE pressure=src==10?g.bLeftTrigger:src==11?g.bRightTrigger:on?255:0;
            (dst==10?l:r)=pressure;
        }else if(on)out|=WORD(1u<<dst);
    }
    g.wButtons=out;g.bLeftTrigger=l;g.bRightTrigger=r;
}
// The discovery thread owns SDL handles. Expose only copied names to
// the presentation thread, with no driver calls in the overlay.
struct Names {
    SRWLOCK lock=SRWLOCK_INIT;
    wchar_t text[4][96]{};
    void set(unsigned port,const char *name){
        wchar_t tmp[192]={};
        if(name)MultiByteToWideChar(CP_UTF8,0,name,-1,tmp,192);
        AcquireSRWLockExclusive(&lock);
        wcsncpy_s(text[port],tmp,_TRUNCATE);
        ReleaseSRWLockExclusive(&lock);
    }
    void get(unsigned port,wchar_t (&target)[96]){
        AcquireSRWLockShared(&lock);
        wcscpy_s(target,text[port]);
        ReleaseSRWLockShared(&lock);
    }
};
inline Names &names(){static Names list;return list;}
// Ignore stick drift, held controls and releases when choosing prompt art.
enum Source { First, Second, Keys };
inline unsigned activity(const XINPUT_GAMEPAD& g,int zone){
    auto stick=[&](int n){return n>zone?1u:n<-zone?2u:0u;};
    return buttons(g)|(stick(g.sThumbLX)<<16)|(stick(g.sThumbLY)<<18)|
        (stick(g.sThumbRX)<<20)|(stick(g.sThumbRY)<<22);
}
struct SoloSelect {
    bool down=false,chord=false;
    bool sample(unsigned mask){
        bool held=(mask&XINPUT_GAMEPAD_BACK)!=0;
        if(held && !down)chord=false;
        if(mask&~unsigned(XINPUT_GAMEPAD_BACK))chord=true;
        bool result=down && !held && !chord;
        down=held;
        return result;
    }
};
struct Profile {
    std::atomic<int> style2{envInt("TP_PAD_STYLE2",0,2,0)},source{First};
    // Shared prompts follow either player. Split-screen P1 remembers its own device.
    std::atomic<bool> p1Keyboard{false};
    void noteInput(int input){
        if(input!=Second)p1Keyboard=input==Keys;
        source=input;
    }
    void disconnected(int port,bool firstConnected){
        if(port==0)p1Keyboard=true;
        if(source==port)noteInput(firstConnected && !p1Keyboard?First:Keys);
    }
    std::atomic<bool> swap2{envInt("TP_SWAP_FACES2",0,1,0)!=0};
    std::atomic<int> slot2{1};
    std::atomic<uint64_t> bindings2{identity()};
    void assign(int player,int value){
        auto &pick=player?slot2:slot;
        auto &other=player?slot:slot2;
        if(other==value)other=pick.load();
        pick=value;
    }
    std::atomic<int> style{envInt("TP_PAD_STYLE",0,2,0)};
    std::atomic<bool> swap{envInt("TP_SWAP_FACES",0,1,0)!=0};
    std::atomic<int> slot{0},hotkey{VK_F1},quitKey{0},strength{100},dead{24};
    std::atomic<uint64_t> bindings{identity()};
    std::atomic<int> keyboard[16]{};
    void translate(XINPUT_GAMEPAD &g,unsigned port=0)const{
        g.wButtons=canonical(port==1?swap2:swap,g.wButtons);
        apply(g,(port==1?bindings2:bindings).load());
    }
    unsigned prompt(unsigned action,unsigned region=0)const{
        int active=source.load(std::memory_order_relaxed);
        if((region==1 && p1Keyboard) || (!region && active==Keys))return 48+unsigned(keyboard[layout[action].guest].load());
        bool two=region==2 || (!region && active==Second);
        int use=(two?style2:style).load(),physical=glyph(use,two?swap2:swap,at(two?bindings2:bindings,int(action)));
        // Zero restores the user's original or Enhanced pack.
        if(use==PlayStation && int(action)==physical)return 0;
        return 1+16*use+physical;
    }
    void resetKeys(){for(auto a:layout)keyboard[a.guest]=a.key;}
    void reset(){
        quitKey=0;
        style=PlayStation;style2=PlayStation;swap=false;swap2=false;slot=0;slot2=1;bindings2=identity();noteInput(First);hotkey=VK_F1;strength=100;dead=24;
        bindings=identity();resetKeys();
    }
    bool used(int key)const{for(auto &k:keyboard)if(k==key)return true;return false;}
    bool bindKey(int action,int key){
        if(!allowed(key,false)||key==hotkey||key==quitKey)return false;
        int i=layout[action].guest;
        for(auto &k:keyboard)if(k==key){k=keyboard[i].load();break;}
        keyboard[i]=key;return true;
    }
    int zone()const{
        int percent=dead.load(std::memory_order_relaxed);
        return percent==24?XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE:percent*32767/100;
    }
    unsigned physical(unsigned logical)const{
        unsigned a=slot.load(),b=slot2.load();
        if(logical==0)return a;
        if(logical==1)return b;
        // Keep every other connected port available exactly once.
        for(unsigned i=0;i<4;i++)if(i!=a && i!=b && logical--==2)return i;
        return logical+2;
    }
    Profile(){
        resetKeys();
        slot=envInt("TP_PAD_SLOT",0,3,0);
        slot2=envInt("TP_PAD_SLOT2",0,3,slot==1?0:1);
        if(slot==slot2)slot2=slot==1?0:1;
        strength=envInt("TP_PAD_STRENGTH",10,100,100);
        dead=envInt("TP_PAD_ZONE",0,50,24);
        const char *digits="0123456789ABCDEF";
        for(int j=0;j<2;j++)if(auto p=std::getenv(j?"TP_PAD_MAP2":"TP_PAD_MAP");p && std::strlen(p)==16){
            uint64_t v=0;int seen=0;
            for(int i=0;i<16;i++){
                auto d=std::strchr(digits,p[i]);if(!d)break;
                seen|=1<<(d-digits);v|=uint64_t(d-digits)<<(4*i);
            }
            if(seen==65535)(j?bindings2:bindings)=v;
        }
        if(auto p=std::getenv("TP_KEY_MAP");p && std::strlen(p)==32){
            bool seen[256]={};
            for(int i=0;i<16;i++){
                auto a=std::strchr(digits,p[i*2]),b=std::strchr(digits,p[i*2+1]);
                int key=a&&b?int((a-digits)*16+(b-digits)):0;
                if(!allowed(key,false)||seen[key]){resetKeys();break;}
                seen[key]=true;keyboard[layout[i].guest]=key;
            }
        }
        int v=envInt("TP_MENU_KEY",1,255,VK_F1);
        if(allowed(v,true)&&!used(v))hotkey=v;
        else if(used(VK_F1))resetKeys();
        const int quit=envInt("TP_QUIT_KEY",0,255,0);
        if(allowed(quit,true) && quit!=VK_F1 && quit!=hotkey && !used(quit))quitKey=quit;
    }
};
inline Profile &profile(){static Profile p;return p;}
}

