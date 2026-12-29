// Offline rasterization of the supplied title models. The camera fits the
// launcher portrait directly, without the title screen's prompts or HUD.
namespace portrait {
using namespace std;
constexpr int W=1216,H=2000;
struct Vertex {float x,y,z,u,v;};

static void readBytes(istream& f,void* p,size_t n){
    require(bool(f.read(static_cast<char*>(p),n)),"Short title scene");
}
static int count(istream& f,int limit){
    int n;readBytes(f,&n,4);
    require(n>0 && n<=limit,"Invalid title batch");
    return n;
}
struct Scene {
    vector<Image> images;
    vector<float> z=vector<float>(W*H);
    vector<Pixel> raster=vector<Pixel>(W*H,Pixel{127,175,224,255});
    vector<Pixel> temp=vector<Pixel>(W*H);
    float horizontal=0,vertical=0;
    Vertex project(Vertex a) const {
        const float depth=21.35f-a.z;
        require(depth>0.1f && depth<500.f && abs(a.x)<250 && abs(a.y)<250 &&
                abs(a.u)<50 && abs(a.v)<50,"Invalid title vertex");
        float k=1/depth;
        return {W*.5f+horizontal+4000*a.x*k,H*.5f+vertical-4000*(a.y-2.98f)*k,k,a.u*k,a.v*k};
    }
    static Pixel sample(const Image& img,float u,float v) {
        float x=(u-floorf(u))*img.w-.5f, y=(v-floorf(v))*img.h-.5f;
        int ix=int(floorf(x)),iy=int(floorf(y));
        float dx=x-ix,dy=y-iy;
        int x0=ix&(img.w-1),x1=(ix+1)&(img.w-1);
        auto a=img.pixels.data()+(iy&(img.h-1))*img.w;
        auto b=img.pixels.data()+((iy+1)&(img.h-1))*img.w;
        Pixel p;
        for(int c=0;c<4;c++)
            p[c]=u8(((1-dx)*a[x0][c]+dx*a[x1][c])*(1-dy)+((1-dx)*b[x0][c]+dx*b[x1][c])*dy+.5f);
        return p;
    }
    void draw(Vertex a,Vertex b,Vertex c,const Image& img){
        float dx=b.x-a.x,dy=b.y-a.y,ex=c.x-a.x,ey=c.y-a.y;
        float area=dx*ey-ex*dy;
        if(fabsf(area)<.0001f)return;
        int x0=max(0,int(min({a.x,b.x,c.x}))),x1=min(W-1,int(max({a.x,b.x,c.x})));
        int y0=max(0,int(min({a.y,b.y,c.y}))),y1=min(H-1,int(max({a.y,b.y,c.y})));
        dx/=area;dy/=area;ex/=area;ey/=area;
        for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
            float px=x+.5f-a.x,py=y+.5f-a.y;
            float s=px*ey-py*ex,t=py*dx-px*dy,r=1-s-t;
            if(min({s,t,r})<-.00001f)continue;
            float depth=r*a.z+s*b.z+t*c.z;
            int i=y*W+x;
            // The dome also wraps behind the title. Clip its near wall.
            if(depth<=z[i] || depth>1.f/16.f)continue;
            float u=(r*a.u+s*b.u+t*c.u)/depth,v=(r*a.v+s*b.v+t*c.v)/depth;
            Pixel p=sample(img,u,v);
            if(p[3]<80)continue;
            z[i]=depth;
            raster[i]=p;
        }
    }
    void blur(int radius){
        for(int pass=0;pass<6;pass++){
            const auto& src=(pass&1)?temp:raster;
            auto& dst=(pass&1)?raster:temp;
            int stride=(pass&1)?W:1,n=(pass&1)?H:W;
            for(int line=0;line<(pass&1?W:H);line++){
                int base=(pass&1)?line:line*W;
                int s[4]={};
                auto add=[&](int x,int factor){
                    auto p=src[base+clamp(x,0,n-1)*stride];
                    for(int j=0;j<4;j++)s[j]+=p[j]*factor;
                };
                for(int i=-radius;i<=radius;i++)add(i,1);
                for(int i=0;i<n;i++){
                    auto& p=dst[base+i*stride];
                    for(int j=0;j<4;j++)p[j]=u8((s[j]+radius)/(2*radius+1));
                    add(i-radius,-1);add(i+radius+1,1);
                }
            }
        }
    }
    void layer(istream& f){
        for(int batch=count(f,512);batch;batch--){
            auto& img=images.at(count(f,int(images.size()))-1);
            vector<Vertex> v(count(f,4096));
            readBytes(f,v.data(),v.size()*sizeof(Vertex));
            for(auto& a:v)a=project(a);
            vector<u16> ids(count(f,32768));
            require(ids.size()%3==0,"Incomplete triangles");
            readBytes(f,ids.data(),ids.size()*2);
            for(size_t i=0;i<ids.size();i+=3)
                draw(v.at(ids[i]),v.at(ids[i+1]),v.at(ids[i+2]),img);
        }
    }
    void render(){
        ifstream f("scene.dat",ios::binary);
        for(int i=count(f,32);i;i--){
            int n=count(f,16<<20);
            auto pos=f.tellg();
            images.push_back(readDDS(f));
            f.seekg(pos+streamoff(n));
        }
        // The Japanese and Korean letterforms have different cap heights.
        // Centre each complete model including its feet and trademark.
        readBytes(f,&horizontal,4);readBytes(f,&vertical,4);
        layer(f); // skyline
        layer(f); // ledge
        auto back=raster;
        blur(20);
        for(int i=0;i<W*H;i++){
            float focus=clamp((z[i]-.026f)*80.f,0.f,1.f);
            for(int j=0;j<3;j++){
                float tone=(raster[i][j]+(back[i][j]-raster[i][j])*focus);
                back[i][j]=u8(tone*(1-.07f*focus));
            }
        }
        fill(raster.begin(),raster.end(),Pixel{});
        layer(f); // title and bin
        auto front=raster;
        blur(16);
        ofstream out("portrait.rgb",ios::binary);
        vector<u8> rgb(W*H*3);
        for(int i=0;i<W*H;i++){
            float coverage=front[i][3]/255.f;
            float shadow=1-.43f*raster[i][3]/255.f;
            for(int j=0;j<3;j++)
                rgb[i*3+j]=u8(clamp((front[i][j]*.93f+4)*coverage+back[i][j]*shadow*(1-coverage)+.5f,0.f,255.f));
        }
        out.write((char*)rgb.data(),rgb.size());out.close();
        require(out.good(),"Title image write failed");
    }
};
}
