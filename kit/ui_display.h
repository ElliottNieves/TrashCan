#pragma once
#include <thread>
// Offline contour rasterizer for flat display art. Coordinates are in
// original texels. Each edge belongs to exactly one cell boundary, even
// where two glyphs are separated by only one unlit texel.
namespace display_art {
using namespace std;
struct Vec {
    float x,y;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y}; }
    Vec operator*(float t) const { return {x*t,y*t}; }
};
static float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y;}
static Vec unit(Vec a){return a*(1.f/sqrtf(max(dot(a,a),.000001f)));}
#include "ui_metal.h"
#include "ui_ranks.h"
struct Node {
    int next[2]={-1,-1};
    Vec pos{};
};
struct Trace {
    int w,h,k;
    vector<Node> nodes;
    vector<int> ids;
    vector<u8> field;
    const vector<Pixel>& pixels;
    vector<Pixel>& output;
    float strength;
    Trace(int W,int H,int K,const vector<Pixel>& in,vector<Pixel>& out,float power)
        :w(W),h(H),k(K),ids(2*w*h,-1),field(w*h),pixels(in),output(out),strength(power){}
    int edge(int x,int y,int axis){
        int i=y*w+x;
        int& id=ids[2*i+axis];
        if(id>=0)return id;
        int a=field[i],b=field[i+(axis?w:1)];
        float t=(127.5f-a)/(b-a);
        Vec along=axis?Vec{0,1}:Vec{1,0};
        Node n;
        n.pos=Vec{float(x),float(y)}+along*t;
        id=int(nodes.size());nodes.push_back(n);
        return id;
    }
    void link(int i,int j){
        Node& a=nodes[i];Node& b=nodes[j];
        a.next[a.next[0]>=0]=j;b.next[b.next[0]>=0]=i;
    }
    void collect(){
        for(int y=0;y<h-1;y++)for(int x=0;x<w-1;x++){
            int i=y*w+x;
            int s=(field[i]>>7)|((field[i+1]>>7)<<1)|
                  ((field[i+w+1]>>7)<<2)|((field[i+w]>>7)<<3);
            if(s==0||s==15)continue;
            int v[4],n=0;
            if(((s>>1)^s)&1)v[n++]=edge(x,y,0);
            if(((s>>2)^(s>>1))&1)v[n++]=edge(x+1,y,1);
            if(((s>>3)^(s>>2))&1)v[n++]=edge(x,y+1,0);
            if(((s>>3)^s)&1)v[n++]=edge(x,y,1);
            if(n==2)link(v[0],v[1]);
            else if(n==4){
                // Resolve diagonal ambiguity without welding adjacent ink.
                if(s==5){link(v[0],v[3]);link(v[1],v[2]);}
                else {link(v[0],v[1]);link(v[2],v[3]);}
            }
        }
    }
    // Fit a tangent on each unbroken run. Stop at an actual corner, a
    // return along another stroke, or a departure from a straight line.
    Vec fitted(int index) const {
        Vec p=nodes[index].pos,best=p;
        int l=index,r=index,left=nodes[l].next[0],right=nodes[r].next[1];
        Vec sum=p;
        for(int span=1;span<=10;span++){
            if(left<0||right<0||left==right||left==r||right==l)break;
            Vec a=nodes[left].pos,b=nodes[right].pos;
            Vec axis=b-a;
            float d=dot(axis,axis);
            if(d<.01f)break;
            Vec normal=unit({-axis.y,axis.x});
            float sag=dot(p-(a+b)*.5f,normal);
            if(fabsf(sag)>.69f || (span>=2 && dot(unit(p-a),unit(b-p))<.59f))break;
            sum=sum+a+b;
            Vec average=sum*(1.f/(1+2*span));
            float move=dot(average-p,normal);
            if(fabsf(move)>.48f)break;
            best=p+normal*(move*(span==1?.60f:span==2?.83f:1.f));
            int old=l;l=left;left=nodes[l].next[nodes[l].next[0]==old];
            old=r;r=right;right=nodes[r].next[nodes[r].next[0]==old];
        }
        return best;
    }
    // Area of a closed contour within each destination texel. Scan the
    // entire span before resolving it, so inside/outside is continuous
    // even where a join folds tightly around a stem or a counter.
    void render(int channel){
        for(int i=0;i<w*h;i++)field[i]=pixels[i][channel];
        if(*min_element(field.begin(),field.end())>=128||*max_element(field.begin(),field.end())<128)return;
        collect();
        vector<Vec> path(nodes.size());
        for(int i=0;i<int(nodes.size());i++)path[i]=fitted(i);
        // Smooth sub-texel wiggles left after line fitting. Leave open
        // atlas boundaries and abrupt corners in place.
        for(int pass=0;pass<2;pass++){
            auto old=path;
            for(int i=0;i<int(nodes.size());i++){
                auto &v=nodes[i];if(v.next[1]<0)continue;
                Vec a=old[v.next[0]],b=old[v.next[1]];
                Vec change=(a+b)*.5f-old[i];
                Vec next=old[i]+change*.42f;
                if(dot(unit(old[i]-a),unit(b-old[i]))>.25f &&
                   dot(next-v.pos,next-v.pos)<.30f)path[i]=next;
            }
        }
        const int W=w*k,H=h*k,S=4;
        vector<vector<float>> rows(H*S);
        for(int n=0;n<int(nodes.size());n++)for(int m:nodes[n].next){
            if(m<=n)continue;
            Vec a=path[n],b=path[m];
            if(a.y>b.y)swap(a,b);
            if(b.y-a.y<.00001f)continue;
            int lo=max(0,int(ceilf((a.y+.5f)*k*S-.5f)));
            int hi=min(H*S,int(ceilf((b.y+.5f)*k*S-.5f)));
            for(int j=lo;j<hi;j++){
                float y=(j+.5f)/(k*S)-.5f;
                rows[j].push_back((a.x+.5f+(b.x-a.x)*((y-a.y)/(b.y-a.y)))*k);
            }
        }
        // High contrast ink is eligible. Compress the weight towards zero
        // around soft shadow ramps, compression noise and painted details.
        struct Range {float lo,hi,power;};
        vector<Range> ranges(w*h);
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            int mn=255,mx=0;
            for(int j=max(0,y-1);j<=min(h-1,y+1);j++)
            for(int i=max(0,x-1);i<=min(w-1,x+1);i++){
                int c=field[j*w+i];
                mn=min(mn,c);mx=max(mx,c);
            }
            float power=mn<128 && mx>=128?clamp((mx-mn-93)/117.f,0.f,1.f):0;
            ranges[y*w+x]={float(mn),float(mx),power};
        }
        vector<float> ink(W);
        for(int y=0;y<H;y++){
            fill(ink.begin(),ink.end(),0.f);
            for(int j=y*S;j<(y+1)*S;j++){
                auto& row=rows[j];
                float sy=clamp((j+.5f)/(S*k)-.5f,0.f,float(h-1));
                int line=int(sy);
                float start=field[line*w]+(sy-line)*(field[min(line+1,h-1)*w]-field[line*w]);
                bool inside=start>=127.5f;
                sort(row.begin(),row.end());
                float x0=0;
                row.push_back(float(W));
                for(float x1:row){
                    if(inside){
                        int left=max(0,int(x0)),right=min(W,int(ceilf(x1)));
                        for(int x=left;x<right;x++)ink[x]+=min(x1,x+1.f)-max(x0,float(x));
                    }
                    inside=!inside;x0=x1;
                }
            }
            for(int x=k/2;x<W-k/2;x++){
                int i=(y/k)*w+x/k;
                auto lim=ranges[i];
                if(!lim.power)continue;
                if(y<k/2||y>=H-k/2)continue;
                float level=clamp(ink[x]/S,0.f,1.f);
                auto &out=output[y*W+x][channel];
                float amount=lim.power*(channel==3?.98f:strength);
                // Preserve soft interior shades where the ink level already
                // agrees with the contour and the local range is multitone.
                float target=lim.lo+level*(lim.hi-lim.lo);
                if(channel!=3 && (lim.lo>24 || lim.hi<232))
                    amount*=.65f;
                out=u8(clamp(out+(target-out)*amount+.5f,0.f,255.f));
            }
        }
    }
};
// Some two-colour BC1 labels were encoded against a grey matte, visible
// as rectangular grey blocks outside the white trim. Only remove exact
// neutral matte connected to clear space on these particular labels.
static void matte(vector<Pixel>& src,int w,int h){
    vector<int> todo;
    auto grey=[](Pixel p){
        return p[3] && p[0]>=64 && p[0]<=106 &&
            max({p[0],p[1],p[2]})-min({p[0],p[1],p[2]})<=6;
    };
    for(int i=0;i<w*h;i++)if(!src[i][3])todo.push_back(i);
    while(!todo.empty()){
        int i=todo.back();todo.pop_back();
        for(int j:{i-w,i+w,i%w?i-1:i,(i+1)%w?i+1:i}){
            if(j>=0&&j<w*h&&grey(src[j])){
                src[j]={0,0,0,0};todo.push_back(j);
            }
        }
    }
}
static vector<Pixel> upscale(vector<Pixel>& src,int w,int h,int k,const string& label){
    if(label.rfind("results/RANK_",0)==0 || label.rfind("results/SMALL_RANK_",0)==0){
        auto letter=label.substr(label.find_last_of('_')+1);
        if((letter.size()==1 && letter[0]>='A' && letter[0]<='E') ||
           letter=="S" || letter=="SS" || letter=="SSS")
            return rank_art(label,w*k,h*k);
    }
    const bool still=label.rfind("ending/",0)==0 || label=="results/BAD_ENDING" ||
        label=="results/GOLD_GOMIBAKO_CLEAR_us" || label=="results/TOTAL_RESULT" ||
        label=="results/TRAINING_CLEAR" || label.rfind("menu/SS_mission",0)==0;
    if(label.rfind("results/",0)==0 && w<=512 && label!="results/Result_Blue_bar")
        matte(src,w,h);
    bool transparent=false;
    // BC1 has no RGB in transparent texels. Extend ink under the edge
    // before resampling, leaving the original alpha and texel positions.
    for(int i=0;i<w*h;i++){
        if(src[i][3]<255)transparent=true;
        if(src[i][3])continue;
        int x=i%w,y=i/w;
        int best=0;
        for(int j=max(0,y-1);j<=min(h-1,y+1);j++)
        for(int u=max(0,x-1);u<=min(w-1,x+1);u++){
            auto p=src[j*w+u];
            int score=p[3]*(u==x||j==y?2:1);
            if(score>best){
                for(int c=0;c<3;c++)src[i][c]=p[c];
                best=score;
            }
        }
    }
    vector<Pixel> dst=sharpen(enlarge(src,w,h,k),w*k,h*k,k);
    if(still)return dst;
    bool page=label.rfind("manual/",0)==0 || label.rfind("ranking/",0)==0 ||
        label.rfind("splash/",0)==0 || label.rfind("menu/StaffRoll",0)==0;
    const auto base=dst;
    auto render=[&](int c){
        Trace edges(w,h,k,src,dst,page?.64f:.91f);
        edges.render(c);
    };
    if(w*h>=131072){
        std::thread a(render,0),b(render,1);
        render(2);
        if(transparent)render(3);
        a.join();b.join();
    }else for(int c=0;c<(transparent?4:3);c++)render(c);
    // Keep a common direction for all three colour components where
    // coverage shifts. Independent edges here can create a coloured rim.
    int W=w*k,H=h*k;
    for(int y=1;y<H-1;y++)for(int x=1;x<W-1;x++){
        int i=y*W+x;
        auto& p=dst[i];const auto& original=base[i];
        if(p==original||!p[3])continue;
        int change[3],total=0;
        for(int c=0;c<3;c++){change[c]=int(p[c])-original[c];total+=abs(change[c]);}
        if(total<5)continue;
        int dx[3],dy[3],xx=0,yy=0;
        for(int c=0;c<3;c++){
            dx[c]=int(base[i+1][c])-base[i-1][c];xx+=dx[c]*dx[c];
            dy[c]=int(base[i+W][c])-base[i-W][c];yy+=dy[c]*dy[c];
        }
        const int *v=xx>yy?dx:dy;
        float correction=0;
        for(int c=0;c<3;c++)correction+=float(v[c])*change[c];
        correction/=max(128,max(xx,yy));
        for(int c=0;c<3;c++)p[c]=u8(clamp(original[c]+.10f*change[c]+.9f*correction*v[c]+.5f,0.f,255.f));
    }
    // Integrate the final coverage over the texel footprint. A separable
    // filter keeps cutouts open at non-integer presentation scales.
    auto tmp=dst;
    for(int pass=0;pass<2;pass++){
        const auto& a=pass?tmp:dst;
        auto& b=pass?dst:tmp;
        int r=pass?W:1;
        for(int y=1;y<H-1;y++)for(int x=1;x<W-1;x++){
            int i=y*W+x;
            for(int c=0;c<4;c++)
                b[i][c]=u8((a[i-r][c]+3*a[i][c]+a[i+r][c]+2)/5);
        }
    }
    silver(dst,W,H,label);
    return dst;
}
} // namespace display_art
