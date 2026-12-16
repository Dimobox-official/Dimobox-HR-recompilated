// A single transparent material in the local 1.1.3.0 cache. Keep the two
// animated UV channels and the mesh basis. Let the beam layer show through.
Texture2D<float4> coating : register(t0);
Texture2D<float4> bump : register(t4);
Texture2D<float4> emission : register(t6);
Texture2D<float4> fine : register(t8);
Texture2D<float4> behind : register(t11);
Texture2D<uint4> stencil : register(t12);
Texture2D<float4> depth : register(t15);
SamplerState detailSampler : register(s0);
SamplerState repeatLinear : register(s2);
SamplerState sceneSampler : register(s6);
SamplerState nearSampler : register(s8);
cbuffer Frame:register(b0) { float4 frame[28]; }
cbuffer Surface:register(b1) { float4 params[8]; }
struct Pixel {
    float4 screen : SV_Position;
    float2 uv : TEXCOORD0;
    float2 animated : TEXCOORD5;
    float4 world : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float4 tangent : TEXCOORD3;
};
float4 main(Pixel i) : SV_Target {
    uint w,h;
    behind.GetDimensions(w,h);
    if(w<2 || h<2) discard;
    // The scene copy can cover a subset of the viewport. The packed
    // depth and stencil pair is indexed by the exact framebuffer pixel.
    float2 address=i.screen.xy*frame[16].xy;
    int3 pixel=int3(int2(i.screen.xy),0);
    uint mask=stencil.Load(pixel).y;
    float z=depth.Load(pixel).r;
    if(z>0.0 && z<1.0) {
        float denom=z*frame[18].x+frame[18].z;
        if((mask&2u)!=0u && abs(denom)>.000001)
            clip(i.world.w-rcp(denom));
        // A foreground edge may lack the stencil bit. Reject it in device
        // space too, with at most two R24 depth units for rounding.
        clip(z+2.0/16777215.0-i.screen.z);
    }
    float3 base=bump.Sample(detailSampler,i.uv).xyz*2-1;
    base.xy+=fine.Sample(detailSampler,i.uv*params[1].xy).xy*2-1;
    float3 bitangent=cross(i.normal,i.tangent.xyz)*i.tangent.w;
    float3 n=normalize(i.tangent.xyz*base.x+bitangent*base.y+i.normal*base.z);
    float edge=pow(saturate(1-abs(dot(n,normalize(i.world.xyz-frame[14].xyz)))),max(1.0,params[4].x));
    float opacity=saturate(coating.Sample(repeatLinear,i.uv).a*params[3].x);
    clip(opacity-.0001);
    float3 pattern=emission.Sample(repeatLinear,i.animated).rgb;
    float3 radiance=pattern*clamp(params[6].xyz,0.0,2.0);
    float arc=smoothstep(.12,.75,max(pattern.g,pattern.b));
    float2 offset=clamp(base.xy*opacity*params[7].x,-.008,.008);
    float2 uv=clamp(address+offset,params[5].xy,params[5].zw);
    if(depth.SampleLevel(nearSampler,uv,0).r<i.screen.z) uv=address;
    float3 bg=behind.SampleLevel(sceneSampler,uv,0).rgb;
    // The scene copy precedes the inner mesh. Use it only as a tint.
    // The actual background is supplied by the live target at blend time.
    float3 glow=min(.14, .090*radiance+.022*saturate(params[2].xyz)*edge);
    float a=opacity*min(.36,.055+edge*.085+arc*.23);
    return float4(saturate(bg)+glow,a);
}
