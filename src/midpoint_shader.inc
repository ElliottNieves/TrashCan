R"TPHLSL(
// All coordinates are in the original 960x540 picture. The game never sees
// these resources. Search symmetric offsets around a point at time 1/2.
Texture2D<float4> older : register(t0);
Texture2D<float4> newer : register(t1);
RWStructuredBuffer<float4> vectors : register(u0);
RWTexture2D<unorm float4> image : register(u1);
SamplerState linearClamp : register(s0);
static const float2 invSize=1.0/float2(960,540);
static const int2 blocks=int2(240,135);
float distanceRGB(float3 a,float3 b){
    return dot(abs(a-b),float3(.30,.55,.15));
}
float3 before(float2 p){return older.SampleLevel(linearClamp,p*invSize,0).rgb;}
float3 after(float2 p){return newer.SampleLevel(linearClamp,p*invSize,0).rgb;}
float cost(float2 p,float2 d){
    float error=0;
    [unroll] for(int j=-1;j<=1;j++){
        [unroll] for(int i=-1;i<=1;i++){
            float2 q=p+float2(i,j)*1.65;
            error+=distanceRGB(before(q-d),after(q+d));
        }
    }
    return error/9.0 + .0009*length(d);
}
[numthreads(8,8,1)]
void Search(uint3 id:SV_DispatchThreadID){
    if(any(id.xy>=blocks))return;
    uint index=id.y*blocks.x+id.x;
    if(index==0){
        // Reuse a real image through hard cuts. No dissolve across scenes.
        float diff=0;
        [loop] for(int k=0;k<144;k++){
            float2 q=(float2(k%16,k/16)+.5)*60.0;
            diff+=distanceRGB(before(q),after(q));
        }
        vectors[blocks.x*blocks.y]=float4(diff/144.0,0,0,0);
    }
    float2 p=id.xy*4.0+2.0;
    float initial=cost(p,0);
    float best=initial;
    float2 d=0;
    if(initial>.009){
        // Include horizontal, vertical and diagonal motion. Refine down to
        // quarter guest pixels to preserve the extra host detail.
        [loop] for(int j=-4;j<=4;j++){
            [loop] for(int i=-4;i<=4;i++){
                float2 test=float2(i,j)*2.5;
                float e=cost(p,test);
                if(e<best){best=e;d=test;}
            }
        }
        [loop] for(float stepSize=1.25;stepSize>.2;stepSize*=.5){
            float2 anchor=d;
            [loop] for(int y=-1;y<=1;y++){
                [loop] for(int x=-1;x<=1;x++){
                    float2 test=anchor+float2(x,y)*stepSize;
                    float e=cost(p,test);
                    if(e<best){best=e;d=test;}
                }
            }
        }
    }
    vectors[index]=float4(d,best,initial);
}
[numthreads(8,8,1)]
void Synthesize(uint3 id:SV_DispatchThreadID){
    uint w,h;older.GetDimensions(w,h);
    if(any(id.xy>=uint2(w,h)))return;
    float4 a=older[id.xy],b=newer[id.xy];
    float err=distanceRGB(a.rgb,b.rgb);
    // Leave stationary text and HUD pixels exactly intact.
    if(err<.008 || vectors[blocks.x*blocks.y].x>.17){image[id.xy]=a;return;}
    float2 p=(id.xy+.5)*float2(960,540)/float2(w,h);
    float2 grid=p*.25-.5;
    int2 cell=(int2)floor(grid);
    float3 result=a.rgb;
    float best=min(.095,err*.92);
    // Use the best supported warp in the four neighbouring blocks. On
    // disocclusion, poor matches or no motion, hold the older endpoint.
    [unroll] for(int j=0;j<2;j++){
        [unroll] for(int i=0;i<2;i++){
            int2 at=clamp(cell+int2(i,j),0,blocks-1);
            float4 m=vectors[at.y*blocks.x+at.x];
            if(m.z>.080 || m.z>.82*m.w)continue;
            float3 left=before(p-m.xy),right=after(p+m.xy);
            float residual=distanceRGB(left,right);
            float confidence=residual+.38*m.z+.007*length(grid-at);
            if(confidence<best){
                result=(left+right)*.5;
                best=confidence;
            }
        }
    }
    image[id.xy]=float4(result,a.a);
}
)TPHLSL"
