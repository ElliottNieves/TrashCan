// SMAA 1x, High preset. Match edges and weights in source pixel space.
// Keep the same output transform as the other final passes, then composite
// the settings overlay separately so its labels stay at native sharpness.
cbuffer Screen : register(b0) { float4 metrics; float2 fit; };
#define SMAA_RT_METRICS metrics
#define SMAA_HLSL_4
#define SMAA_PRESET_HIGH
#include "third_party/smaa/SMAA.hlsl"

Texture2D input0 : register(t0);
Texture2D input1 : register(t1);
Texture2D input2 : register(t2);
struct Fragment { float4 position : SV_Position; float2 uv : TEXCOORD0; };
Fragment fullscreen(uint id : SV_VertexID) {
    Fragment v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}
float2 edges(Fragment v) : SV_Target {
    float4 offsets[3];
    SMAAEdgeDetectionVS(v.uv, offsets);
    return SMAAColorEdgeDetectionPS(v.uv, offsets, input0);
}
float4 weights(Fragment v) : SV_Target {
    float4 offsets[3];
    float2 pixel;
    SMAABlendingWeightCalculationVS(v.uv, pixel, offsets);
    return SMAABlendingWeightCalculationPS(v.uv, pixel, offsets, input0, input1, input2, 0);
}
float4 blend(Fragment v) : SV_Target {
    float2 uv = (v.uv - .5) * fit + .5;
    if (any(uv < 0) || any(uv > 1)) return float4(0,0,0,1);
    float4 offset;
    SMAANeighborhoodBlendingVS(uv, offset);
    return SMAANeighborhoodBlendingPS(uv, offset, input0, input1);
}
