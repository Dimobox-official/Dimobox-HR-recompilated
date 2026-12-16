// Direct, full-resolution non-diffuse refraction only. CB1 slot numbers
// are derived from the shader metadata before the PS is created.
Texture2D<float4> distortion : register(t1);
Texture2D<float4> scene : register(t11);
Texture2D<float4> depth : register(t15);
SamplerState wrapLinear : register(s2);
SamplerState mirrorLinear : register(s6);
SamplerState clampPoint : register(s8);
cbuffer Particle : register(b1) {
    float4 values[RECT_INDEX + 1];
};
struct Pixel { float4 position:SV_Position; float4 tint:COLOR0; float2 uv:TEXCOORD0; };
float4 main(Pixel i) : SV_Target {
    uint w, h;
    scene.GetDimensions(w,h);
    if (w < 2 || h < 2) discard;
    float2 dim = float2(w,h);
    float2 uv = i.position.xy / dim;
    float4 rect = values[RECT_INDEX];
    // Outside the copy the color buffer may be stale or uninitialized.
    // Do not write an entire sprite with a stretched copy of one edge.
    clip(min(uv - rect.xy, rect.zw - uv));
    float2 scale = values[RECT_INDEX >= 3 ? 1 : 0].zw;
    float2 normal = distortion.SampleLevel(wrapLinear,i.uv,0).rg - .5;
    float a = saturate(i.tint.a);
    float2 warped = uv + normal * scale * a;
    float z = depth.SampleLevel(clampPoint,warped,0).r;
    // Original code sets scale to zero behind an occluder. In that case
    // the current render target already contains the undistorted pixel.
    clip(z - i.position.z);
    warped = clamp(warped,rect.xy,rect.zw);
    float2 shift = (warped - uv) * dim;
    clip(dot(shift,shift) - .0001);
    float3 src = scene.SampleLevel(mirrorLinear,warped,0).rgb;
    float3 center = scene.Load(int3(int2(i.position.xy),0)).rgb;
    // Equal samples have no optical effect. Retain the live target including
    // subsequently drawn light instead of overwriting it with the older copy.
    float3 d = abs(src - center);
    clip(max(d.x,max(d.y,d.z)) - .5/1023.0);
    return float4(src,a);
}
