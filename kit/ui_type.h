#pragma once
// Offline layout in stock texels (including the non-square
// credit projection). Integrate coverage before converting to straight RGBA.
#include <map>
#include <objidl.h>
#include <windows.h>
#include <gdiplus.h>
#undef small

namespace marks {
using namespace Gdiplus;
using std::vector;
using std::string;
using P=PointF;
constexpr unsigned white=0xffffffff,black=0xff000000;
struct Gdi {
    ULONG_PTR cookie=0;
    Gdi(){GdiplusStartupInput in;require(GdiplusStartup(&cookie,&in,nullptr)==Ok,"GDI+ startup");}
    ~Gdi(){GdiplusShutdown(cookie);}
};
struct Plate {
    static constexpr int S=12,N=S/4;
    int x,y,w,h;
    vector<Pixel> data;
    Bitmap image;
    Graphics g;
    Plate(int x,int y,int w,int h,unsigned base=black):x(x),y(y),w(w),h(h),
        data(w*S*h*S),image(w*S,h*S,w*S*4,PixelFormat32bppPARGB,(BYTE*)data.data()),g(&image){
        require(g.GetLastStatus()==Ok,"Cannot allocate artwork");
        g.Clear(Color(base));g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.ScaleTransform(S,S);g.TranslateTransform(float(-x),float(-y));
    }
    void store(vector<Pixel>& out,int width){
        g.Flush(FlushIntentionSync);
        require(g.GetLastStatus()==Ok && x>=0 && y>=0 && x+w<=width &&
            size_t(y+h)*width*16<=out.size(),"Artwork bounds");
        for(int j=0;j<h*4;j++)for(int i=0;i<w*4;i++){
            int a=0,r=0,b=0,c=0;
            for(int v=j*N;v<(j+1)*N;v++)for(int u=i*N;u<(i+1)*N;u++){
                auto p=data[v*w*S+u];a+=p[3];b+=p[0];c+=p[1];r+=p[2];
            }
            auto ch=[&](int f){return u8(a?std::min(255,(255*f+a/2)/a):255);};
            out[(4*y+j)*width*4+4*x+i]={ch(r),ch(c),ch(b),u8((a+N*N/2)/(N*N))};
        }
    }
    void fill(GraphicsPath &p,unsigned color=white){
        SolidBrush b{Color(color)};g.FillPath(&b,&p);
    }
    void poly(std::initializer_list<P> pts,unsigned color=white){
        GraphicsPath p;p.AddPolygon(pts.begin(),int(pts.size()));fill(p,color);
    }
    void oval(float x,float y,float rx,float ry,unsigned color=white){
        SolidBrush b{Color(color)};g.FillEllipse(&b,x-rx,y-ry,2*rx,2*ry);
    }
    void line(float x,float y,float r,float b,float width,unsigned color=white){
        Pen pen{Color(color),width};g.DrawLine(&pen,x,y,r,b);
    }
    void bar(float x,float y,float r,float b,unsigned color=white){
        SolidBrush ink{Color(color)};g.FillRectangle(&ink,x,y,r-x,b-y);
    }
    void type(const wchar_t* text,const wchar_t* family,int style,
              float l,float t,float r,float b,float slant=0,float border=0,float glint=0){
        FontFamily face(family);GraphicsPath path;
        require(face.IsAvailable() && path.AddString(text,-1,&face,style,160,P(0,0),StringFormat::GenericTypographic())==Ok,"Font missing");
        RectF bounds;
        Matrix shear(1,0,-slant,1,0,0);path.Transform(&shear);path.GetBounds(&bounds);
        float sx=(r-l)/bounds.Width,sy=(b-t)/bounds.Height;
        Matrix place(sx,0,0,sy,l-sx*bounds.X,t-sy*bounds.Y);path.Transform(&place);
        if(!border){fill(path);return;}
        Pen edge(Color(white),2*border);edge.SetLineJoin(LineJoinRound);
        g.DrawPath(&edge,&path);
        LinearGradientBrush brush(P(l,t),P(l,t+glint),Color(0xff515151),Color(black));
        brush.SetWrapMode(WrapModeTileFlipXY);
        float blend[]={0,1,1},pos[]={0,.39f,1};
        brush.SetBlend(blend,pos,3);g.FillPath(&brush,&path);
    }
};


static void start(vector<Pixel>&out,int w,bool title){
    Plate a(0,0,1024,128,0);
    auto text=[&](const wchar_t* s,float l,float t,float r,float b,float edge,
                  const wchar_t *family=L"Arial Black",int style=FontStyleRegular,float tilt=.21f){
        a.type(s,family,style,l,t,r,b,tilt,edge,b-t+1);
    };
    text(L"PUSH",466.1f,title?3.f:4.f,559.7f,title?19.f:20.f,1.85f);
    text(L"START",312,31.7f,506.8f,58.3f,2);
    text(L"button",523.6f,29,710.7f,58.3f,2);
    if(title){
        text(L"Trash Panic is a trademark of Sony Computer Entertainment America Inc.",9.5f,65,1015.2f,83.1f,1.75f,L"Verdana",FontStyleBold);
        text(L"\u00a9",160,85,200,125,1.85f,L"Arial",FontStyleBold,0);
        text(L"2009 Sony Computer Entertainment Inc.",206.6f,94,855,118,1.8f,L"Arial",FontStyleBold,0);
    }else{
        text(L"Trash Panic is a trademark of Sony Computer Entertainment America Inc.",135.5f,69,877,83,1.5f,L"Verdana",FontStyleBold);
        text(L"\u00a9",250,85,275,109,1.6f,L"Arial",FontStyleBold,0);
        text(L"2009 Sony Computer Entertainment Inc.",286.5f,90,773,108,1.6f,L"Arial",FontStyleBold,0);
    }
    std::fill(out.begin(),out.end(),Pixel{255,255,255,0});a.store(out,w);
}
static void button(vector<Pixel>&out,int w,const string&label){
    Plate a(0,0,64,64,0);
    float c=(label=="menu/BATU_BUTTON"||label=="menu/MARU_BUTTON")?32:32.5f;
    a.oval(c,32,15.25f,15.25f);a.oval(c,32,13.75f,13.75f,black);
    if(label=="menu/BATU_BUTTON"){
        a.line(24.6f,24.6f,39.4f,39.4f,1.62f,0xff80a4ef);
        a.line(24.6f,39.4f,39.4f,24.6f,1.62f,0xff80a4ef);
    }else if(label=="menu/MARU_BUTTON"){
        a.oval(c,32,10.05f,10.05f,0xfff70019);a.oval(c,32,8.55f,8.55f,black);
    }else if(label=="menu/SIKAKU_BUTTON"){
        a.bar(23.6f,23.1f,41.4f,40.9f,0xffffadf7);a.bar(25,24.5f,40,39.5f,black);
    }else{
        a.poly({{32.5f,20.9f},{42.1f,38.8f},{22.9f,38.8f}},0xff33fbb7);
        a.poly({{32.5f,24},{39.8f,37.4f},{25.2f,37.4f}},black);
    }
    a.store(out,w);
}
static void pad(vector<Pixel>&out,int w,bool vertical,bool horizontal){
    Plate a(0,0,31,64,0);
    // Rotate about the centre, preserving the white gap between wedges.
    for(int d=0;d<4;d++)if((d&1)?horizontal:vertical){
        auto wedge=[&](float k,unsigned color){
            P p[5]={{-4-k,-13-k},{4+k,-13-k},{4+k,-6+k*.42f},{0,-1.1f+k*1.5f},{-4-k,-6+k*.42f}};
            for(auto &v:p){
                for(int j=0;j<d;j++)v=P(-v.Y,v.X);
                v.X+=15;v.Y+=32;
            }
            SolidBrush ink{Color(color)};a.g.FillPolygon(&ink,p,5);
        };
        wedge(.93f,white);wedge(0,black);
    }
    a.store(out,w);
}
struct Text { const char *letters; int y,cap; vector<int> bounds; };
static const std::map<string,Text> labels={
    {"menu/SELECT_us",{"SELECT",26,12,{34,46,46,59,59,70,70,84,84,95,96,110}}},
    {"menu/NET_RANKING_us",{"ONLINERANKING",10,12,{5,18,18,32,31,41,42,48,48,61,61,73,77,90,89,102,103,117,117,130,129,135,135,149,149,160}}},
    {"menu/ACCEPT_us",{"ACCEPT",24,12,{3,20,21,34,34,47,46,60,59,75,76,91}}},
    {"menu/CANCEL_us",{"CANCEL",24,12,{4,16,15,30,31,47,47,59,58,72,71,82}}},
    {"menu/BOX_CHANGE_us",{"CHANGECAN",9,12,{5,17,17,32,31,46,47,62,63,76,76,89,95,107,106,121,122,138}}},
    {"menu/PauseRelease_us",{"RESUMEGAME",25,20,{4,27,27,49,48,69,70,93,93,126,125,147,158,179,178,203,205,238,237,259}}},
    {"menu/RETRY_us",{"RETRY",21,20,{5,29,28,51,51,74,72,96,98,121}}},
    {"menu/Returntomenu_us",{"RETURNTOMENU",23,20,{6,26,26,44,45,64,64,84,83,103,103,125,135,154,154,173,182,210,210,228,227,250,251,270}}}
};

// Normalized caps from the project's original type studies. These are
// generic letter outlines, independent of the game's texture data.
static const std::map<char,vector<vector<int>>> caps={
    {'A', {{2,500,97,352,310,6,314,2,329,2,481,1,487,6,501,250,513,506,510,508,503,509,372,509,368,506,368,501,366,412,361,408,209,409,205,412,151,501,147,507,143,509,5,510,2,510,-1,506}, {280,284,279,288,281,290,361,289,363,288,365,284,366,237,367,139,365,133,360,139}}},
    {'C', {{2,279,13,229,24,198,43,160,63,131,86,105,120,74,147,55,178,39,224,20,250,13,292,5,342,1,411,4,441,8,491,20,510,28,513,33,480,141,476,144,415,128,376,123,338,125,315,128,288,136,258,151,240,164,223,179,211,194,199,214,190,237,185,252,182,268,182,294,188,321,195,337,204,347,216,358,227,365,246,373,262,377,300,382,331,380,361,377,392,371,418,363,422,363,426,367,427,371,397,483,392,489,357,499,319,507,277,511,231,511,212,510,162,503,124,491,98,479,71,461,48,441,32,422,16,395,6,364,1,337,0,302}}},
    {'E', {{2,502,87,200,143,10,146,2,152,0,485,-1,507,-1,510,0,512,2,512,14,485,109,481,115,474,117,437,117,269,117,264,121,245,189,249,192,437,193,445,196,447,200,446,208,420,300,416,308,411,310,404,310,214,311,211,316,190,387,192,390,196,391,210,391,411,392,416,399,387,502,382,511,9,512,5,512,2,509,1,506}}},
    {'G', {{2,281,8,248,24,198,35,173,58,135,82,106,112,76,150,50,177,35,207,23,245,12,279,5,336,1,380,2,442,10,495,23,506,27,513,31,514,35,499,85,484,135,480,143,476,144,449,135,411,125,362,118,336,118,309,121,290,125,264,134,233,151,218,162,203,177,179,210,168,235,160,264,157,285,157,314,164,343,168,352,178,364,188,374,203,383,226,390,256,393,286,390,292,385,312,318,309,316,264,316,259,314,257,310,283,221,286,219,362,219,472,219,480,221,481,227,477,248,431,414,413,477,407,481,347,499,302,506,241,511,210,511,169,507,127,498,97,486,70,470,53,456,31,431,19,410,9,385,1,348,0,306}}},
    {'H', {{3,477,97,33,102,11,110,1,239,0,246,4,247,11,213,179,217,185,250,185,324,185,329,183,362,33,368,11,374,2,504,1,510,4,511,18,500,77,408,509,397,514,273,514,267,514,262,508,265,486,299,333,295,323,183,323,176,347,144,501,138,513,3,513,-2,508,-2,501}}},
    {'I', {{3,495,147,211,254,6,259,3,266,1,496,1,507,2,512,6,511,11,490,53,256,510,246,512,3,512,-2,506}}},
    {'K', {{2,501,35,372,122,15,127,1,130,0,249,0,254,2,254,11,212,179,211,183,212,187,213,188,329,36,358,0,481,-1,507,0,511,2,512,6,510,9,395,147,314,247,314,252,331,303,396,488,401,506,398,510,266,511,256,511,253,509,187,296,183,301,179,316,161,394,130,507,124,510,8,511,5,510,2,507}}},
    {'L', {{2,501,188,6,192,1,197,0,386,0,390,6,373,54,247,383,249,385,254,387,500,387,510,389,512,395,511,403,478,498,472,510,462,513,12,513,2,510,0,506}}},
    {'M', {{2,476,68,55,75,11,81,1,235,0,238,11,243,223,245,274,248,283,339,3,343,0,506,-1,512,4,511,26,469,311,441,494,435,512,343,514,335,513,333,508,363,296,386,157,385,145,288,428,266,501,260,512,173,513,169,513,166,508,156,141,151,157,96,508,94,513,89,514,2,513,-2,508}}},
    {'N', {{2,497,120,15,124,5,127,2,137,1,275,2,279,11,298,126,324,292,327,288,374,75,391,6,394,2,398,1,481,1,507,1,512,6,512,15,432,348,398,497,394,510,388,512,346,512,246,512,241,510,219,369,198,196,194,203,143,416,122,501,119,510,114,512,5,512,0,510,-1,506}}},
    {'O', {{2,294,13,244,27,202,38,177,53,148,79,110,105,81,139,52,175,30,212,14,263,2,304,-2,359,1,396,10,433,26,448,35,462,48,477,65,489,81,497,98,504,119,508,135,512,164,511,198,508,227,504,248,493,289,486,310,474,335,456,368,445,385,424,410,400,436,363,466,333,482,308,494,278,503,238,511,175,512,157,511,116,503,101,498,76,486,57,473,39,455,24,435,12,410,5,389,1,368,-1,331}, {156,293,154,327,158,352,166,368,179,381,186,386,201,391,234,391,252,386,274,373,293,356,312,331,334,289,342,268,352,231,357,202,356,169,350,148,341,135,330,126,319,121,300,118,271,120,249,129,234,139,212,160,200,177,186,202,169,244,159,277}}},
    {'P', {{3,498,111,33,117,11,121,4,131,-1,168,-1,399,1,436,9,454,17,476,33,494,56,505,78,511,108,511,152,505,189,498,211,480,249,458,278,436,301,399,325,357,340,308,346,198,346,192,349,157,501,149,512,9,512,3,508}, {222,219,229,228,283,228,314,221,326,214,342,197,351,174,353,145,347,130,338,119,320,112,253,111,248,115,245,122}}},
    {'R', {{2,505,93,187,131,45,142,6,146,2,151,0,293,-1,361,-1,394,2,428,10,450,19,471,32,488,49,497,62,504,80,509,97,511,118,508,157,502,179,497,191,485,213,477,226,450,253,424,270,405,278,379,285,376,290,383,293,399,308,407,321,411,333,419,385,432,506,431,510,424,512,312,512,286,512,280,510,277,506,272,407,269,372,265,355,262,346,252,336,234,331,200,332,196,334,148,511,140,512,6,512,2,510}, {230,217,234,219,297,218,315,213,331,205,344,191,354,174,358,161,359,148,354,131,342,120,327,116,263,115,256,117,247,144}}},
    {'S', {{2,473,34,371,39,366,42,365,94,380,134,389,168,394,193,395,212,394,245,387,260,379,272,364,275,356,275,348,271,338,262,329,238,317,175,296,142,281,123,269,116,262,105,248,98,237,92,221,88,198,88,171,93,144,100,125,115,98,126,83,145,63,160,51,179,39,219,20,263,8,319,2,355,1,422,8,477,20,499,27,511,33,512,37,511,40,489,110,477,142,473,143,466,142,422,128,381,120,348,116,322,116,285,120,274,124,262,133,254,144,253,156,254,164,259,171,263,175,289,188,363,212,389,224,411,240,423,252,434,268,441,283,445,298,448,321,445,352,441,368,431,395,420,414,409,429,390,448,352,475,319,491,278,503,223,511,186,513,149,511,79,503,6,487,0,483}}},
    {'T', {{2,107,34,6,38,1,42,-1,502,-1,506,-1,512,6,497,49,479,112,474,118,462,121,331,121,327,121,325,124,213,482,205,506,200,511,196,512,38,512,34,511,31,506,149,124,145,121,6,121,0,116}}},
    {'U', {{3,304,60,53,75,4,80,0,182,-1,223,-1,228,4,226,25,163,295,159,324,161,352,170,369,193,382,211,382,235,376,247,370,265,350,279,324,297,260,347,39,354,11,358,4,366,0,402,0,503,0,510,4,511,11,487,124,434,338,416,380,396,413,366,447,330,475,283,497,253,505,205,511,158,511,116,505,68,488,39,467,27,454,7,416,1,388,-1,366,0,324}}},
    {'Y', {{3,-1,170,0,172,4,213,187,221,184,285,83,342,0,503,-1,511,4,267,335,232,487,225,505,200,509,96,509,65,507,61,501,64,480,98,335,97,328,1,18,-1,4}}},
};

// Integrate each scanline in output space. Keep each glyph in its own
// local box, including the sliver of white between L and the next glyph.
static void lettering(vector<Pixel>& out,int w,int h,const string& name,const Text& t){
    using namespace std;
    constexpr int k=4, samples=8;
    int W=w*k,H=h*k;
    if(t.bounds.back()>w || t.y+t.cap>h)return;
    vector<float> mask(W*H),shine(W*H),crossings;
    for(int i=0;t.letters[i];i++){
        float x0=t.bounds[2*i],x1=t.bounds[2*i+1];
        if(name=="menu/SELECT_us"){
            if(i==2)x1=69.45f;
            if(i==3)x0=70.65f;
        }
        for(int y=t.y*k;y<(t.y+t.cap)*k;y++)for(int s=0;s<samples;s++){
            float v=((y+(s+.5f)/samples)/k-t.y)/t.cap;
            float row=v*512;
            crossings.clear();
            for(auto& ring:caps.at(t.letters[i])){
                int a=int(ring.size())-2;
                for(int b=0;b<int(ring.size());a=b,b+=2){
                    float y0=ring[a+1],y1=ring[b+1];
                    if((y0>row)==(y1>row))continue;
                    float at=ring[a]+(ring[b]-ring[a])*(row-y0)/(y1-y0);
                    crossings.push_back(k*(x0+(x1-x0)*at/512));
                }
            }
            sort(crossings.begin(),crossings.end());
            for(size_t j=1;j<crossings.size();j+=2){
                float l=crossings[j-1],r=crossings[j];
                for(int x=int(l);x<r && x<W;x++){
                    mask[y*W+x]+=(min(r,x+1.f)-max(l,float(x)))/samples;
                    if(t.cap==12){
                        float u=((x+.5f)/k-x0)/(x1-x0);
                        shine[y*W+x]=65*clamp(1.23f-u*.87f-v*2.08f,0.f,1.f);
                    }
                }
            }
        }
    }
    // The ink is black over the game's white keyline. Derive the
    // coverage of that keyline from the same silhouettes, not the
    // old low resolution mask. Keep the SELECT arrows untouched.
    int left=name=="menu/SELECT_us"?26*k:0;
    for(int y=0;y<H;y++)for(int x=left;x<W;x++){
        float a=0;
        if(y>=(t.y-3)*k && y<(t.y+t.cap+3)*k && x<(t.bounds.back()+3)*k){
            for(int j=max(y-8,0);j<=min(H-1,y+8)&&a<1;j++)
                for(int i=max(x-8,0);i<=min(W-1,x+8);i++){
                    float v=mask[j*W+i];
                    if(v>0)a=max(a,clamp(7.85f+min(1.f,v)-sqrtf(float((x-i)*(x-i)+(y-j)*(y-j))),0.f,1.f));
                }
        }
        auto &p=out[y*W+x];
        // Pad the outside of these eight white outlines with white as
        // well, so bilinear sampling cannot pull in black from alpha 0.
        u8 v=(u8)roundf(255.f-(251.f-shine[y*W+x])*min(1.f,mask[y*W+x]));
        p={v,v,v,(u8)roundf(255*a)};
    }
}

// Identical uploads can have different locale suffixes. Use one layout
// regardless of which name was encountered first in the active archives.
static const char* calibrated(const string& id,int w,int h){
    static constexpr struct {const char* label;const char* key;int w,h;} sheets[]={
        {"hud/Stage1_start_us","5468396fd9532e51486653dd80ee71c352f3995edb99d281f50af035598e13b8",1024,128},
        {"hud/Stage2_start_us","a6eb2bb945222adc5a40f187bf8ea9a2f80b21311f28d4b309e7f858580f9058",1024,128},
        {"hud/Stage3_start_us","e08bd12f9da5e9d023b05872465ec44ec80a3c916ae8d87c89855387c97f9395",1024,128},
        {"hud/Stage4_start_us","11e045e7d389e73be7c81ede2473c73b0a23298511e5273906a83827f5e7f93b",1024,128},
        {"hud/Stage5_start_us","4be9285aea3d28d45b3c0679e83d409728cf82713eabd7440da9edc96ff7b92e",1024,128},
        {"hud/Stage6_start_us","fd0eec2b8cf660c1de6cadef3ba80fafcc0c87824978141712a4d87fc3b3c360",1024,128},
        {"hud/Boss_us","bca7b776e6dc0ba35406244fc510a7122cb7498ad218816209914b72ffcf2b75",256,64},
        {"hud/Boss_info_us","d41ea49d9c57d4ae8cda48f6a4d2f3c40afce7baa0c3064347a766f46dae5ef1",256,256},
        {"title/PRESS_START_us","accf1a4d158993a13bf79e7bfa07812baec4ad335641cf4389c1f4ab9b39b5b1",1024,256},
        {"menu/BATU_BUTTON","65355344c3c1d7e4645aa77c5f811cf96c52669cf1955e619ba42b803f715ef8",64,64},
        {"menu/MARU_BUTTON","c9b6bad939ffabc0125bb98bc7b878f933254a7c5caeac194e2afed8e53a09b8",64,64},
        {"menu/SIKAKU_BUTTON","98753adb95c4e008d8a4d07705c01edce343ccac61c52a9971909890326dbad3",64,64},
        {"menu/SANKAKU_BUTTON","41812b339a7b4aa450d9137d7f053b153aaaa35698b504c8218cd99a93f058b4",64,64},
        {"menu/ACCEPT_us","a26eb13fd68dced7421e5ee4e2508fc2f3adc12564348b5e24d6b5827858a9e6",128,64},
        {"menu/BOX_CHANGE_us","bbd82eb9408eaeeb52ace10b2e54694900b225ba2e90ff08d2b299c8df628285",256,32},
        {"menu/CANCEL_us","6f52033e8026a236f123db37cb9e5a474112bd01cdc251259c78d3ab1da54cf5",128,64},
        {"menu/MISSION_SELECT_us","8c71a948b3074e2f2c328e2c669596b1da21923a6da4a5561d55593df4b178fb",256,64},
        {"menu/MODE_SELECT_TATE_us","b9e6497d975ffc680da270266dc6386f1a64a3335f6335a2bf0b759bd601021f",256,64},
        {"menu/MODE_SELECT_TATEYOKO_us","cffe2c85277665846d1e93a88c00b85924f5a0342077ad7ce36b738fc54c6fb7",256,64},
        {"menu/PAGE_NEXTPREV_us","fa5e94fd6e4a29e8abab8b27ebab17df746413d7b75308d44b31501926b73c7d",256,64},
        {"menu/SELECT_us","3e41c6cc1954902669282896881816a8ff1b4379c98f7c04b0de4a5988609177",256,64},
        {"menu/NET_RANKING_us","b99a37b3f3b0f99b5e941dc820cea10e08b50c1ca5d45f77518fb43b79e33357",256,32},
        {"menu/PauseRelease_us","2093ec1ff4315d18edaf8ff63587b3c1aff3f622b74fc7b839f241ac47dd1926",512,64},
        {"menu/RETRY_us","9934d84eee24a1519904e0169823197938c8825d5e3914633b7bab33636be349",256,64},
        {"menu/PRESS_START_us","b10a79344853a140ab414dd836aaabda55f375d8352884c5d3c56180acd721f6",1024,256},
        {"menu/Returntomenu_us","85c1cd55352a2851201761a8c74450523a00f69683dfb3c34c4fa90d1ac07b69",512,64},
    };
    for(const auto& item:sheets)
        if(id==item.key && w==item.w && h==item.h)return item.label;
    return nullptr;
}

static void finish(const string& l,vector<Pixel>&out,int w,int h,int k){
    if(k!=4)return;
    static Gdi startup;
    auto text=labels.find(l);
    if(text!=labels.end())lettering(out,w,h,l,text->second);
    if((l=="menu/PRESS_START_us" || l=="title/PRESS_START_us") && w==1024 && h>=128){
        // Optional Windows fonts. The source-based filter remains available
        // on stripped-down or regional Windows installations.
        if(FontFamily(L"Arial Black").IsAvailable() && FontFamily(L"Arial").IsAvailable() &&
           FontFamily(L"Verdana").IsAvailable())start(out,w,l[0]=='t');
    }else if(w==64 && h==64 && (l=="menu/BATU_BUTTON" || l=="menu/MARU_BUTTON" ||
             l=="menu/SIKAKU_BUTTON" || l=="menu/SANKAKU_BUTTON"))button(out,w,l);
    else if(w==256 && h==64 && (l=="menu/MODE_SELECT_TATE_us" || l=="menu/MODE_SELECT_TATEYOKO_us")){
        if(FontFamily(L"Arial Black").IsAvailable()){
            Plate a(0,0,256,64,0);
            a.type(L"MODE",L"Arial Black",FontStyleRegular,34.5f,25.75f,97,38.25f,.22f,2,13);
            a.type(L"SELECT",L"Arial Black",FontStyleRegular,105.2f,25.75f,181.9f,38.25f,.22f,2,13);
            a.store(out,w);
        }
        pad(out,w,true,l.find("YOKO")!=string::npos);
    }else if(w>=31 && h>=64){
        if(l=="menu/SELECT_us")pad(out,w,true,false);
        else if(l=="menu/MISSION_SELECT_us"||l=="menu/PAGE_NEXTPREV_us")pad(out,w,false,true);
    }
}
}
