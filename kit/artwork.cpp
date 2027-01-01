// Local, offline artwork compiler. Reads only the verified selection prepared
// by artwork.py. This tool has no game, graphics driver or network dependency.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <stdexcept>
namespace fs=std::filesystem;
using u8=uint8_t; using u16=uint16_t; using u32=uint32_t; using u64=uint64_t;
enum { TEX_FMT_DXT1=0x86,TEX_FMT_DXT23=0x87,TEX_FMT_DXT45=0x88 };
static u8 remap_comp(const u8 s[4],u32,u32 index){return s[index];}
#include "../src/ui_bc.h"
using Pixel=std::array<u8,4>;
static u32 word(const u8 *p){u32 v;memcpy(&v,p,4);return v;}
static void require(bool ok,const char *what){if(!ok)throw std::runtime_error(what);}
struct Axis {
    int a,b,c,d;
    float f;
    Axis(int x,int size,int factor){
        const float at=(x+.5f)/factor-.5f;
        int i=(int)std::floor(at);
        a=std::max(i-1,0); b=std::max(i,0);
        c=std::min(i+1,size-1); d=std::min(i+2,size-1);
        f=at-i;
    }
};
// Cubic Hermite with no overshoot. Use the slope of both neighbours,
// bounded to the local interval. The same filter runs on RGB and alpha.
// Straight colour under zero alpha can be meaningful to the PS3 shader.
static u8 filter(int a,int b,int c,int d,float f){
    if(b==c)return (u8)b;
    float k=(float)(c-b),left=(c-a)*.5f,right=(d-b)*.5f;
    float lo=std::min(0.f,2*k),hi=std::max(0.f,2*k);
    left=std::clamp(left,lo,hi);right=std::clamp(right,lo,hi);
    float x=b+f*(left+f*(3*k-2*left-right+f*(left+right-2*k)));
    // Mild edge contrast, bounded by the actual input pair. Leave gentle
    // gradients, including baked screen lines, at their cubic value.
    float strength=std::clamp((std::abs(k)-16.f)/160.f,0.f,1.f)*.18f;
    float y=x+strength*(x-(b+c)*.5f);
    return (u8)(std::clamp(y,(float)std::min(b,c),(float)std::max(b,c))+.5f);
}
static std::vector<Pixel> enlarge(const std::vector<Pixel>& src,int w,int h,int scale){
    std::vector<Pixel> tmp(w*scale*h),dst(w*scale*h*scale);
    std::vector<Axis> kernel;
    for(int x=0;x<w*scale;x++)kernel.emplace_back(x,w,scale);
    for(int y=0;y<h;y++){
        auto p=&src[y*w];
        for(int x=0;x<w*scale;x++){
            const auto &s=kernel[x];
            for(int j=0;j<4;j++)
                tmp[y*w*scale+x][j]=filter(p[s.a][j],p[s.b][j],p[s.c][j],p[s.d][j],s.f);
        }
    }
    for(int y=0;y<h*scale;y++){
        Axis s(y,h,scale);
        auto row=[&](int i){return tmp.data()+i*w*scale;};
        const auto a=row(s.a),b=row(s.b),c=row(s.c),d=row(s.d);
        auto out=dst.data()+y*w*scale;
        for(int x=0;x<w*scale;x++)for(int j=0;j<4;j++)
            out[x][j]=filter(a[x][j],b[x][j],c[x][j],d[x][j],s.f);
    }
    return dst;
}
// Sharpen existing transitions in the UI, including the coverage channel.
// The low-contrast dead zone keeps the CRT pattern and compression noise
// intact. Never create a new bright or dark fringe outside the local range.
static std::vector<Pixel> sharpen(const std::vector<Pixel>& src,int w,int h,int scale){
    std::vector<Pixel> dst=src;
    const int r=scale/2;
    for(int y=r;y<h-r;++y)for(int x=r;x<w-r;++x){
        int i=y*w+x;
        for(int k=0;k<4;k++){
            int c=src[i][k], l=src[i-r][k], t=src[i-r*w][k],
                b=src[i+r*w][k], a=src[i+r][k];
            int mn=std::min({c,l,t,b,a}),mx=std::max({c,l,t,b,a});
            if(mx-mn<24 || c==mn || c==mx)continue;
            int contrast=std::min(mx-mn-24,80);
            float correction=std::clamp((4*c-l-t-b-a)*(contrast*(.72f/320.f)),-22.f,22.f);
            dst[i][k]=(u8)std::clamp(int(c+correction+.5f),mn,mx);
        }
    }
    return dst;
}
static void verify(){
    for(int scale:{2,4}){
        for(int i=0;i<256;i++)for(int j=0;j<256;j++)for(int k=0;k<scale;k++){
            auto v=filter(255,i,j,0,(k+.5f)/scale);
            require(v>=std::min(i,j)&&v<=std::max(i,j),"ringing");
        }
        std::vector<Pixel> lines(128);
        for(int y=0;y<8;y++)for(int x=0;x<16;x++)lines[y*16+x]={(u8)(y&1?71:83),120,173,(u8)(x<8?0:255)};
        auto out=sharpen(enlarge(lines,16,8,scale),16*scale,8*scale,scale);
        for(int y=0;y<8*scale;y++)for(int x=0;x<16*scale;x++){
            auto p=out[y*16*scale+x];
            require((p[0]<77)==!!((y/scale)&1) && p[1]==120 && p[2]==173,"lost scanline or flat colour");
            require((p[3]<128)==(x<8*scale),"moved alpha edge");
        }
    }
    std::cout<<"PASS interval bounds, flat colour, scanline phase and alpha transition at 2x and 4x\n";
}

struct Image {
    int w=0,h=0;
    std::vector<Pixel> pixels;
};
static Image readDDS(std::istream& f) {
    u8 hdr[128];
    require(bool(f.read((char*)hdr,sizeof(hdr))) && !memcmp(hdr,"DDS ",4),"Expected DDS");
    int w=word(hdr+16),h=word(hdr+12);
    int fmt=!memcmp(hdr+84,"DXT1",4)?0x86:!memcmp(hdr+84,"DXT3",4)?0x87:!memcmp(hdr+84,"DXT5",4)?0x88:0;
    require(fmt && w>=4 && h>=4 && w<=4096 && h<=4096 && !(w%4) && !(h%4),"Unsupported texture");
    unsigned stride=fmt==0x86?8:16;
    std::vector<u8> data(w/4*h/4*stride);
    require(bool(f.read((char*)data.data(),data.size())),"Short BC level");
    Image image{w,h,std::vector<Pixel>(w*h)};
    for(int y=0;y<h;y+=4)for(int x=0;x<w;x+=4)
        tp_art_bc(data.data()+(y/4*(w/4)+x/4)*stride,fmt,0xaae4,image.pixels[y*w+x].data(),4*w);
    return image;
}
#include "portrait.h"
#include "ui_display.h"
#include "ui_type.h"
#include "ui_fit.h"

// Work in a private staging directory. Only publish files after every
// requested output has been checked by the caller.
struct Compressor {
    using Alloc=void*(*)(int);
    using Encode=size_t(*)(void*,const void*,size_t,void*,size_t);
    using Free=void(*)(void*);
    HMODULE lib;
    Encode encode;
    Free release;
    void* state;
    Compressor(){
        // Resolve against the kit root even if it contains non-ASCII characters.
        wchar_t exe[4096];
        DWORD n=GetModuleFileNameW(nullptr,exe,4096);
        require(n && n<4096,"Unknown artwork tool path");
        auto file=fs::path(exe).parent_path().parent_path()/"build-probe"/"libdeflate.dll";
        lib=LoadLibraryExW(file.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        require(lib,"Missing bundled compression library");
        auto alloc=(Alloc)GetProcAddress(lib,"libdeflate_alloc_compressor");
        encode=(Encode)GetProcAddress(lib,"libdeflate_zlib_compress");
        release=(Free)GetProcAddress(lib,"libdeflate_free_compressor");
        require(alloc && encode && release,"Missing compression interface");
        state=alloc(2);
        require(state,"Could not create artwork compressor");
    }
    ~Compressor(){release(state);FreeLibrary(lib);}
    void save(const std::string& id,u32 w,u32 h,const std::vector<Pixel>& pixels,std::mutex& gate){
        std::vector<u8> packed(pixels.size()*4);
        auto n=encode(state,pixels.data(),packed.size(),packed.data(),packed.size()-1);
        auto stored=n?n:pixels.size()*4;
        // Workers compress independently. Check space and commit one file at
        // a time so two writers cannot both claim the same free space.
        std::lock_guard<std::mutex> lock(gate);
        require(fs::space(".").available>=stored+16+(256u<<20),"More space is needed for Enhanced UI.");
        std::ofstream out(id+".tprgba",std::ios::binary);
        out.write(n?"TPRGBA2":"TPRGBA1",8);
        out.write((char*)&w,4);out.write((char*)&h,4);
        if(n)out.write((char*)packed.data(),n);
        else out.write((char*)pixels.data(),packed.size());
        out.close();require(out.good(),"Texture write failed. Check free disk space.");
    }
};
struct TextureJob {
    std::string id,mode,label;
    int scale;
};
static std::vector<TextureJob> readJobs(){
    std::vector<TextureJob> list;
    std::set<std::string> seen;
    std::ifstream jobs("jobs.tsv");require(jobs.good(),"Expected UI texture list");
    std::string line;
    while(std::getline(jobs,line)){
        auto tab=line.find('\t');
        require(tab==64 && line.find_first_not_of("0123456789abcdef")==tab,"Invalid texture key");
        auto id=line.substr(0,64);
        // artwork.py already deduplicates by renderer key. Never race two
        // recipes targeting the same file, even with a malformed manifest.
        require(seen.insert(id).second,"Duplicate UI texture key");
        auto delim=line.find('\t',tab+1);
        require(delim!=line.npos && delim+3<line.size() && line[delim+2]=='\t',"Invalid texture recipe");
        auto mode=line.substr(tab+1,delim-tab-1),label=line.substr(delim+3);
        int k=line[delim+1]-'0';
        require((k==2 || k==4) && (mode=="sharp" || mode=="display"),"Unknown texture recipe");
        list.push_back({id,mode,label,k});
    }
    require(jobs.eof(),"Could not read UI texture list");
    return list;
}
static void buildTexture(const TextureJob& job,Compressor& compressor,std::mutex& gate){
    std::ifstream f(job.id+".dds",std::ios::binary);
    Image src=readDDS(f);
    int w=src.w,h=src.h,k=job.scale;
    require((w<=1024 && h<=1024)||(w==512 && (h==2048 || h==4096)),"Unsupported interface dimensions");
    require(h<=1024 || k==2,"Oversized staff roll");
    std::vector<Pixel> dst;
    if(!splash_fit::apply(job.id,src,k,dst)){
        const char* layout=marks::calibrated(job.id,w,h);
        const std::string label=layout?layout:job.label;
        dst=job.mode=="sharp"?sharpen(enlarge(src.pixels,w,h,k),w*k,h*k,k):
                             display_art::upscale(src.pixels,w,h,k,label);
        if(layout){
            // A few calibrated prompts share GDI+ startup and font services.
            std::lock_guard<std::mutex> lock(gate);
            marks::finish(label,dst,w,h,k);
        }
    }
    compressor.save(job.id,w*k,h*k,dst,gate);
}
static unsigned workerBudget(size_t jobs,unsigned cores,u64 availableMB){
    // Leave 1 GiB free, then reserve 768 MiB per active sheet for the image,
    // contour scratch, decoded pixels and private compression buffers.
    if(availableMB<1024+2*768)return 1;
    return unsigned(std::max<size_t>(1,std::min<size_t>({4,jobs,cores,(availableMB-1024)/768})));
}
static unsigned workerCount(size_t jobs){
    MEMORYSTATUSEX mem{sizeof(mem)};
    DWORD_PTR mask=0,system=0;
    if(!GlobalMemoryStatusEx(&mem)||!GetProcessAffinityMask(GetCurrentProcess(),&mask,&system))return 1;
    auto mb=std::min(mem.ullAvailPhys,mem.ullAvailPageFile)>>20;
    unsigned cores=0;
    for(;mask;mask&=mask-1)++cores;
    unsigned limit=workerBudget(jobs,cores,mb);
    // A diagnostic cap may reduce concurrency, never raise the safe limit.
    if(const char* s=std::getenv("TP_ART_WORKERS");s && *s>='1' && *s<='4' && !s[1])
        limit=std::min(limit,unsigned(*s-'0'));
    return limit;
}
static void buildUI(){
    const auto jobs=readJobs();
    if(jobs.empty())return;
    size_t next=0,completed=0;
    std::mutex gate;
    std::exception_ptr error;
    auto run=[&]{
        try{
            Compressor compressor;
            for(;;){
                size_t i;
                {
                    std::lock_guard<std::mutex> lock(gate);
                    if(error||next==jobs.size())return;
                    i=next++;
                }
                buildTexture(jobs[i],compressor,gate);
                std::lock_guard<std::mutex> lock(gate);
                if(++completed%25==0)std::cout<<"Preparing Enhanced UI  "<<completed<<" textures"<<std::endl;
            }
        }catch(...){
            std::lock_guard<std::mutex> lock(gate);
            if(!error)error=std::current_exception();
        }
    };
    std::array<std::thread,3> others;
    unsigned count=workerCount(jobs.size());
    for(unsigned i=1;i<count;i++){
        try{others[i-1]=std::thread(run);}
        catch(...){break;} // The calling thread can finish even if no extra thread starts.
    }
    run();
    for(auto& worker:others)if(worker.joinable())worker.join();
    if(error)std::rethrow_exception(error);
}
int main(int argc,char **argv)try{
    require(argc==2,"Expected operation");
    if(!strcmp(argv[1],"portrait"))portrait::Scene().render();
    else if(!strcmp(argv[1],"interface"))buildUI();
    else if(!strcmp(argv[1],"verify")){
        verify();
        require(workerBudget(30,8,512)==1 && workerBudget(30,8,2559)==1 &&
                workerBudget(30,8,2560)==2 && workerBudget(30,1,8192)==1 &&
                workerBudget(2,8,8192)==2 && workerBudget(30,64,8192)==4,
                "Unexpected artwork worker budget");
        Image blank{1024,1024,std::vector<Pixel>(1024*1024)};
        std::vector<Pixel> out;
        for(const auto& sheet:splash_fit::sheets){
            require(!splash_fit::apply(sheet.key,blank,4,out) && out.empty(),
                    "Blank texture accepted for edge fitting");
            for(size_t j=0;j<sheet.count;j++){
                const auto& h=sheet.hints[j];
                require(h.edge>=-2 && h.edge<int(sheet.edges) &&
                        std::abs(h.dx)<=256 && std::abs(h.dy)<=256,"Edge adjustment out of range");
            }
        }
        require(!marks::calibrated(std::string(64,'0'),256,64),
                "Unknown prompt accepted for typography");
        std::cout<<"PASS source-specific layout guards and edge correction bounds\n";
    }
    else throw std::runtime_error("Unknown artwork operation");
    return 0;
}catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
