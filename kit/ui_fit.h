#pragma once
// Only applied to verified DDS content. The hint table refers to the
// ordered edges of the locally decoded surface. No absolute coordinates,
// retail pixel data, image masks or standalone logo paths are in the table.
namespace splash_fit {
struct Offset { int edge; int16_t dx,dy; }; // 1/32 source texel
struct Sheet { const char* key; size_t edges; int ink; const Offset* hints; size_t count; };
#include "ui_edges.inc"

struct Point { float x,y; };
constexpr int width=4096, samples=4;
using Spans=std::vector<std::vector<float>>;
static void segment(Spans& spans,Point a,Point b){
    if(a.y>b.y)std::swap(a,b);
    int low=std::max(0,int(std::ceil(a.y*samples-.5f)));
    int high=std::min(width*samples,int(std::ceil(b.y*samples-.5f)));
    for(int y=low;y<high;y++){
        float t=((y+.5f)/samples-a.y)/(b.y-a.y);
        spans[y].push_back(a.x+t*(b.x-a.x));
    }
}
static void paint(Spans& spans,std::vector<Pixel>& out,Pixel colour){
    for(int y=0;y<width;y++){
        std::array<float,width> alpha{};
        int first=width,last=0;
        for(int s=0;s<samples;s++){
            auto& xs=spans[y*samples+s];
            std::sort(xs.begin(),xs.end());
            for(size_t p=1;p<xs.size();p+=2){
                float l=std::max(0.f,xs[p-1]),r=std::min(float(width),xs[p]);
                first=std::min(first,int(l));last=std::max(last,int(std::ceil(r)));
                for(int x=int(l);x<r;x++)alpha[x]+=(std::min(x+1.f,r)-std::max(float(x),l))/samples;
            }
            xs.clear();
        }
        for(int x=first;x<last;x++)if(alpha[x]>0){
            auto& p=out[y*width+x];
            float f=std::min(1.f,alpha[x]);
            for(int c=0;c<3;c++)p[c]=u8(p[c]+f*(colour[c]-float(p[c]))+.5f);
        }
    }
}
static bool apply(const std::string& id,const Image& src,int scale,std::vector<Pixel>& out){
    if(src.w!=1024 || src.h!=1024 || scale!=4)return false;
    const Sheet* sheet=nullptr;
    for(auto& item:sheets)if(id==item.key){sheet=&item;break;}
    if(!sheet)return false;
    std::vector<Point> edges;
    edges.reserve(sheet->edges);
    for(int y=1;y<1023;y++)for(int x=1;x<1023;x++){
        int n=y*1024+x,d=0;
        for(int i:{n-1,n+1,n-1024,n+1024})for(int c=0;c<3;c++)
            d=std::max(d,std::abs(src.pixels[n][c]-src.pixels[i][c]));
        if(d>=38)edges.push_back({x+.5f,y+.5f});
    }
    if(edges.size()!=sheet->edges)return false;
    const Pixel white={255,255,255,255};
    std::vector<Pixel> inks={white};
    if(sheet->ink==2)inks={{158,5,22,255},{214,212,214,255}};
    if(sheet->ink==3)inks={{150,150,150,255},white,{255,243,0,255}};
    if(sheet->ink==4)inks={{255,179,0,255},{151,148,148,255},{252,252,252,255}};
    Pixel background=sheet->ink==5?Pixel{4,2,0,255}:Pixel{0,0,0,255};
    out.assign(width*width,background);
    Spans spans(width*samples);
    Point start{},last{};
    int count=0;
    size_t layer=0;
    for(size_t j=0;j<sheet->count;j++){
        const auto& h=sheet->hints[j];
        if(h.edge==-2){
            if(count || layer>=inks.size())return false;
            paint(spans,out,inks[layer++]);
        }else if(h.edge==-1){
            if(count<3)return false;
            segment(spans,last,start);
            count=0;
        }else{
            if(size_t(h.edge)>=edges.size() || std::abs(h.dx)>256 || std::abs(h.dy)>256)return false;
            Point local=edges[h.edge];
            Point p={(local.x+h.dx/32.f)*scale,(local.y+h.dy/32.f)*scale};
            if(count++)segment(spans,last,p);else start=p;
            last=p;
        }
    }
    return !count && layer==inks.size();
}
} // namespace splash_fit
