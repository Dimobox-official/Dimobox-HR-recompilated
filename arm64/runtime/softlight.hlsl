// Gentle directional fill for the single unshadowed daylight variant.
// Operates before albedo and fog, not over the final color or interface.
Texture2D<float4> geometry : register(t12);
SamplerState geometrySampler : register(s7);
cbuffer Screen : register(b0) { float4 reserved[16]; float4 screenScale; }
cbuffer Sun : register(b1) { float4 color; float4 spare; float4 towardSun; }

float4 main(float4 screen : SV_Position) : SV_Target {
    // G-buffer storage and the current viewport need not have the same size.
    float2 uv = screen.xy * screenScale.xy;
    float3 encoded = geometry.SampleLevel(geometrySampler, uv, 0).yzw * 2.0 - 1.0;
    float3 n = float3(encoded.xy,encoded.z * sqrt(max(.001,1.0-dot(encoded.xy,encoded.xy))));
    float3 sun = towardSun.xyz;
    float diffuse = saturate(dot(n,sun));
    // Replace the missing diffuse bounce of culled lamps. Limit sky fill
    // in scenes where the game sets a dim or colored directional light.
    // Keep a wide diffuse floor and remove the view-dependent half-vector.
    float3 fill = min(float3(.16,.18,.20), max(color.rgb,0.0)*1.25);
    return float4(color.rgb*(diffuse*.60) + fill, 0.0);
}
