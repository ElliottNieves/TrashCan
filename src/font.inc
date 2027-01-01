// Local system-font fallback for all editions. The game still constructs,
// positions, colors and composites its own strings. Layouts follow RPCS3's
// Emu/Cell/Modules/cellFont.h and the US PPU callers in 0x65100..0x670cc.
#pragma comment(lib,"gdi32.lib")
#include <cmath>
#include <atomic>
#include <vector>
#include <cstdlib>
namespace tp_font {
using C=ppu_context;
constexpr uint32_t bad=0x80540002, library=0x20dff000;
static std::atomic<unsigned> slots{0};
static void put(uint32_t a,float f) {
    uint32_t v; std::memcpy(&v,&f,4); vm_write32(a,v);
}
static float get(uint32_t a) {
    uint32_t v=vm_read32(a);float f;std::memcpy(&f,&v,4);return f;
}
static bool valid(uint32_t a){return a>=0x10000 && (a<=0x2fffff00 || (a>=0xd0000000 && a<0xdfffff00));}
struct Raster {
    HDC dc=CreateCompatibleDC(nullptr);
    HFONT fonts[7]{};
    TEXTMETRICW metrics[7]{};
    bool measured[7]{};
    struct Choice { uint16_t ch; int index; } choices[256]{};
    bool measure(TEXTMETRICW &out){
        if(current<0)return false;
        if(!measured[current]){
            if(!GetTextMetricsW(dc,&metrics[current]))return false;
            measured[current]=true;
        }
        out=metrics[current];
        return true;
    }
    int current=-1;
    HGDIOBJ initial=dc?GetCurrentObject(dc,OBJ_FONT):nullptr;
    int size=0, width=0;
    bool italic=false,bold=false;
    unsigned slot=slots++;
    void clear(){
        if(dc && initial)SelectObject(dc,initial);
        current=-1;
        std::memset(measured,0,sizeof measured);
        std::memset(choices,0,sizeof choices);
        for(auto &f:fonts){if(f)DeleteObject(f);f=nullptr;}
    }
    ~Raster(){clear();if(dc)DeleteDC(dc);}
    bool choose(int index){
        static const wchar_t *names[]={L"Arial",L"Yu Gothic",L"MS Gothic",
            L"Microsoft JhengHei",L"Malgun Gothic",L"Microsoft YaHei",L"Segoe UI Symbol"};
        if(index==current)return true;
        auto &f=fonts[index];
        if(!f)f=CreateFontW(-size,0,0,0,bold?FW_BOLD:FW_NORMAL,italic,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_TT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,names[index]);
        if(!f || !SelectObject(dc,f))return false;
        current=index;
        return true;
    }
    bool select(uint32_t a,uint32_t ch=0) {
        float h=get(a+4),w=get(a);
        int px=(h>=1 && h<=180)?int(h+.5f):22;
        int em=(w>=1 && w<=180)?int(w+.5f):px;
        bool b=get(a+16)>.45f, i=get(a+8)>.1f;
        if (!dc || slot>=16) return false;
        if(size!=px || width!=em || i!=italic || b!=bold){
            clear();
            size=px;width=em;italic=i;bold=b;
        }
        if(ch<0x100 || ch>0xffff)return choose(0);
        // GetGlyphOutlineW does not perform font linking. Select the same
        // installed face for measurement, the guest mask and enhanced ink.
        static const int preference=[]{
            const char *lang=getenv("PS3_LANG");
            if(lang && !strcmp(lang,"ko"))return 4;
            if(lang && !strcmp(lang,"zh-t"))return 3;
            return 1;
        }();
        wchar_t c=wchar_t(ch);
        auto &cached=choices[(ch*0x9e3779b1u)>>24];
        if(cached.ch==ch && choose(cached.index))return true;
        int first=(ch>=0xac00 && ch<=0xd7af)?4:preference;
        const int order[]={0,first,1,2,3,4,5,6};
        unsigned seen=0;
        for(int n:order){
            if(seen&(1u<<n))continue;
            seen|=1u<<n;
            WORD glyph=0xffff;
            if(choose(n) && GetGlyphIndicesW(dc,&c,1,&glyph,GGI_MARK_NONEXISTING_GLYPHS)==1 &&
               glyph!=0xffff && glyph!=0){
                cached={uint16_t(ch),n};
                return true;
            }
        }
        return choose(0);
    }
};
static thread_local Raster face;
#include "font_cache.inc"
#include "font_display.inc"
static void init(C* c) {
    uint32_t dest=c->gpr[5];
    if(!valid(dest) || !face.dc || !VirtualAlloc(vm_base+library,0x101000,MEM_COMMIT,PAGE_READWRITE)) {c->gpr[3]=bad;return;}
    vm_write32(dest,library); c->gpr[3]=0;
    std::fprintf(stderr,"[font] system glyph fallback initialized\n");
}
static void open(C* c) {
    uint32_t a=c->gpr[5]; c->gpr[3]=bad;
    if(!valid(a)) return;
    put(a,22);put(a+4,22);put(a+8,0);vm_write32(a+12,0);put(a+16,0);
    c->gpr[3]=0;
}
static void instance(C* c) {
    uint32_t a=c->gpr[3], b=c->gpr[4];c->gpr[3]=bad;
    if(!valid(a)||!valid(b)) return;
    for(unsigned j=0;j<20;j+=4) vm_write32(b+j,vm_read32(a+j));
    c->gpr[3]=0;
}
static void scale(C* c) {
    uint32_t a=c->gpr[3];c->gpr[3]=bad;
    if(!valid(a))return;
    put(a,float(c->fpr[1]));put(a+4,float(c->fpr[2]));c->gpr[3]=0;
}
template<unsigned offset> static void effect(C* c) {
    uint32_t a=c->gpr[3];c->gpr[3]=bad;
    if(valid(a)){put(a+offset,float(c->fpr[1]));c->gpr[3]=0;}
}
static void bind(C* c) {
    uint32_t a=c->gpr[3];c->gpr[3]=bad;
    if(valid(a)){vm_write32(a+12,c->gpr[4]); c->gpr[3]=0;}
}
static void layout(C* c) {
    uint32_t a=c->gpr[3],p=c->gpr[4];c->gpr[3]=bad;
    if (!valid(a)||!valid(p)||!face.select(a)) return;
    TEXTMETRICW t{};if(!face.measure(t))return;
    put(p,float(t.tmAscent));put(p+4,float(t.tmHeight));put(p+8,float(t.tmExternalLeading));c->gpr[3]=0;
}
static void code(C* c) {
    if(valid(c->gpr[5])) vm_write32(c->gpr[5],0);
    if(valid(c->gpr[6])) vm_write32(c->gpr[6],c->gpr[4]);
    c->gpr[3]=0;
}
static void scissor(C* c) {
    uint32_t s=c->gpr[3]; c->gpr[3]=bad;if(!valid(s))return;
    vm_write32(s+20,c->gpr[4]);vm_write32(s+24,c->gpr[5]);
    vm_write32(s+28,c->gpr[4]+c->gpr[6]);vm_write32(s+32,c->gpr[5]+c->gpr[7]); c->gpr[3]=0;
}
static void surface(C* c) {
    uint32_t s=c->gpr[3];c->gpr[3]=bad;if(!valid(s))return;
    for(unsigned j=0;j<5;j++)vm_write32(s+4*j,c->gpr[4+j]);
    vm_write32(s+20,0);vm_write32(s+24,0);
    vm_write32(s+28,c->gpr[7]);vm_write32(s+32,c->gpr[8]);c->gpr[3]=0;
}
// 0x65284 has just decoded the character at r18-1 for ASCII. The
// original line pointer stays in r31 only for the first character.
// Keep layout/advances in guest units. Fit the GDI ink to the smaller
// em and centre it inside this one run's original rectangle.
static constexpr char ending_line[]="Play with more kindness to the Earth!";
struct EndingRun {
    uint32_t next=0,surface=0,font=0;
    unsigned i=0;
    int w=0,h=0;
    double centre=0,top=0;
};
static thread_local EndingRun ending;
static bool ending_ink(C *c,uint32_t a,uint32_t s,uint32_t ch,MAT2 &matrix,double &pen){
    const uint32_t next=uint32_t(c->gpr[18]);
    if(c->gpr[16]!=s || c->gpr[22]!=a || c->gpr[17]!=c->gpr[8] ||
       !valid(next) || face.width==face.size)return false;
    if(ch=='P' && c->gpr[31]+1==next){
        ending={};
        // Usually a different caption. Don't scan beyond a committed
        // region even when the UTF-8 string ends on a page boundary.
        if(!valid(next-1))return false;
        auto src=vm_base+next-1;
        MEMORY_BASIC_INFORMATION region{};
        if(!VirtualQuery(src,&region,sizeof region) || region.State!=MEM_COMMIT ||
           (region.Protect&(PAGE_GUARD|PAGE_NOACCESS)) ||
           uintptr_t(src)+sizeof ending_line>uintptr_t(region.BaseAddress)+region.RegionSize ||
           std::memcmp(src,ending_line,sizeof ending_line))return false;
        double width=0;
        if(face.width>face.size){
            for(unsigned i=0;i<sizeof ending_line-1;i++){
                GLYPHMETRICS g{};
                if(GetGlyphOutlineW(face.dc,ending_line[i],GGO_METRICS,&g,0,nullptr,&matrix)==GDI_ERROR)return false;
                width+=g.gmCellIncX+(i?c->fpr[26]:0.);
            }
            if(!(width>0 && width<16384))return false;
        }
        ending={next,s,a,0,face.width,face.size,pen+width*.5,c->fpr[2]};
        static std::atomic<unsigned> hits{0};
        if(hits++<4)std::fprintf(stderr,"[font] ending line em=%dx%d surface=%ux%u stride=%u\n",
            face.width,face.size,vm_read32(s+12),vm_read32(s+16),vm_read32(s+8));
    }
    if(next!=ending.next || ending.i>=sizeof ending_line-1 || s!=ending.surface ||
       a!=ending.font || ending.top!=c->fpr[2] || face.width!=ending.w ||
       face.size!=ending.h || ch!=uint32_t(ending_line[ending.i])){
        ending={};
        return false;
    }
    ++ending.i;
    ++ending.next;
    if(face.width<face.size)matrix.eM22=matrix.eM11;
    else{
        matrix.eM11=matrix.eM22;
        pen=ending.centre+(pen-ending.centre)*face.size/face.width;
    }
    return true;
}
template<bool draw> static void glyph(C* c) {
    const uint32_t a=c->gpr[3], ch=c->gpr[4], p=c->gpr[draw?8:5], s=c->gpr[5], t=c->gpr[9];
    c->gpr[3]=bad;
    if(!valid(a)||!face.select(a,ch))return;
    MAT2 matrix{};
    matrix.eM11.value=face.width/face.size;
    matrix.eM11.fract=((face.width%face.size)*65536)/face.size;
    matrix.eM22.value=1;
    double pen=c->fpr[1];
    MAT2 ink=matrix;
    const bool fit=draw && valid(s) && valid(t) && ending_ink(c,a,s,ch,ink,pen);
    auto *entry=native_glyph(ch,matrix,draw && !fit);
    if(!entry)return;
    GLYPHMETRICS g=entry->metric;
    DWORD len=entry->length;
    int w=g.gmBlackBoxX,h=g.gmBlackBoxY,bx=g.gmptGlyphOrigin.x,by=g.gmptGlyphOrigin.y;
    // GDI returns a nonzero black box but no bitmap for a space.
    // Preserve advance even when there are no pixels to composite.
    if(!len)w=h=0;
    if(valid(p)) {
        float m[]={float(w),float(h),float(bx),float(by),float(g.gmCellIncX),0,0,float(face.size)};
        for(unsigned j=0;j<8;j++)put(p+4*j,m[j]);
    }
    if(draw && valid(s) && valid(t)) {
        if(fit){
            matrix=ink;
            entry=native_glyph(ch,matrix,true);
            if(!entry)return;
            g=entry->metric;
            len=entry->length;
            w=len?g.gmBlackBoxX:0;h=len?g.gmBlackBoxY:0;
            bx=g.gmptGlyphOrigin.x;by=g.gmptGlyphOrigin.y;
        }
        // Original PPC loops at 0x652c8 and 0x65ef8 consume one byte of
        // coverage per pixel and do their own blend or copy.
        const uint32_t image=0x20e00000u+face.slot*65536;
        int pitch=vm_read32(s+4),stride=vm_read32(s+8),row=(w+3)&~3;
        if(pitch<=0 || (stride!=1 && stride!=4) || row*h>int(len))return;
        if(!entry->copy(vm_base+image))return;
        // 0x65284 passes the top of a line. GDI's glyph origin is relative
        // to its baseline. Use the same ascent returned by layout().
        TEXTMETRICW tm{};
        if(!face.measure(tm)) return;
        int x=int(pen)+bx, y=int(c->fpr[2])+tm.tmAscent-by;
        if(fit && face.width<face.size)
            y-=int(std::lround(.5*(tm.tmAscent-tm.tmDescent)*(face.size-face.width)/face.size));
        int l=int(vm_read32(s+20)),top=int(vm_read32(s+24)),r=int(vm_read32(s+28)),bottom=int(vm_read32(s+32));
        if(r>int(vm_read32(s+12)))r=vm_read32(s+12);
        if(bottom>int(vm_read32(s+16)))bottom=vm_read32(s+16);
        int sx=x<l?l-x:0,sy=y<top?top-y:0;
        if(x+w>r)w=r-x;if(y+h>bottom)h=bottom-y;
        w-=sx;h-=sy;x+=sx;y+=sy;
        if(w<=0||h<=0){w=h=sx=sy=0;}
        // The RGBA copy at 0x653A8 reads a pair whenever its destination
        // is 8-byte aligned, even on the last pixel. Give it a transparent
        // byte beyond the clipped mask, never a pixel from the next row.
        // Keep the one-byte glyph cache and all advance metrics unchanged.
        if(stride==4 && w){
            const int old_row=row;
            if(sx+w==row)row+=4;
            if(sy+h>65536/row)return;
            // A wider pitch can overlap later source rows. Move bottom up.
            for(int j=sy+h-1;j>=sy;--j){
                uint8_t *dst=vm_base+image+j*row+sx;
                if(row!=old_row)std::memmove(dst,vm_base+image+j*old_row+sx,w);
                dst[w]=0;
            }
        }
        if(stride==4)remember(s,ch,matrix,int(c->fpr[2]),x,y,w,h,sx,sy,bx,by,vm_base+image,row);
        vm_write32(t,image+sy*row+sx); vm_write32(t+4,row);vm_write32(t+8,w);vm_write32(t+12,h);
        vm_write32(t+16,vm_read32(s)+y*pitch+x*stride);vm_write32(t+20,pitch);
        static std::atomic<unsigned> n{0};
        if(stride==4 && n++<30)std::fprintf(stderr,"[font] glyph %04X size=%dx%d origin=%.2f,%.2f at %d,%d %dx%d dst=%08X\n",ch,face.width,face.size,double(c->fpr[1]),double(c->fpr[2]),x,y,w,h,vm_read32(s));
    }
    c->gpr[3]=0;
}
static void fixed(C*c){c->gpr[3]=0;} // Single system library, 72 dpi, no renderer allocation.
}
#include "local_text.h"
void tp_font_start(){
    ps3_hle_register_ctx(0xcc1633cc,"l10n_get_converter",tp_text::converter);
    ps3_hle_register_ctx(0xa298cad2,"l10n_convert_str",tp_text::convert);
    using namespace tp_font;
#define FONT(id,name,fn) ps3_hle_register_ctx(id,"cellFont" #name, +[](C *c) { \
    static std::atomic<unsigned> n{0}; \
    uint32_t a=c->gpr[3]; tp_font::fn(c); \
    if(n++<3)std::fprintf(stderr,"[font] " #name " %08X %08X %08X %08X %08X %08X %08X %.2f %.2f -> %08X\n",a, \
      unsigned(c->gpr[4]),unsigned(c->gpr[5]),unsigned(c->gpr[6]),unsigned(c->gpr[7]),unsigned(c->gpr[8]),unsigned(c->gpr[9]), \
      double(c->fpr[1]),double(c->fpr[2]),unsigned(c->gpr[3])); })
    FONT(0x7a0a83c4,InitLibraryFreeTypeWithRevision,init);
    FONT(0x073fa321,OpenFontsetOnMemory,open);
    FONT(0x29329541,OpenFontInstance,instance);
    FONT(0x042e74e3,CreateRenderer,fixed);
    FONT(0x66a23100,BindRenderer,bind);
    FONT(0xfb3341ba,SetResolutionDpi,fixed);
    FONT(0x70f3e728,SetScalePoint,scale);
    FONT(0x297f0e93,SetScalePixel,scale);
    FONT(0x227e1e3c,SetupRenderScalePixel,scale);
    FONT(0x25253fe4,SetEffectWeight,effect<16>);
    FONT(0xa6dc25d1,SetupRenderEffectWeight,effect<16>);
    FONT(0x8657c8f5,SetEffectSlant,effect<8>);
    FONT(0x78d05e08,SetupRenderEffectSlant,effect<8>);
    FONT(0x1387c45c,GetHorizontalLayout,layout);
    FONT(0x698897f8,GetVerticalLayout,layout);
    FONT(0x98ac5524,GetFontIdCode,code);
    FONT(0xd8eaee9f,GetCharGlyphMetrics,glyph<false>);
    FONT(0x2da9fd9d,GetRenderCharGlyphMetrics,glyph<false>);
    FONT(0x88be4799,RenderCharGlyphImage,glyph<true>);
    FONT(0x90b9465e,RenderSurfaceInit,surface);
    FONT(0xb422b005,RenderSurfaceSetScissor,scissor);
    FONT(0xf16379fa,UnbindRenderer,fixed);
    FONT(0xb276f1f6,CloseFont,fixed);
    FONT(0x21ebb248,DestroyRenderer,fixed);
    FONT(0x40d40544,EndLibrary,fixed);
#undef FONT
}
