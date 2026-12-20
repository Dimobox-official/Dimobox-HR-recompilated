#include "stereo.hpp"

#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>

extern void vrLog(const char* fmt, ...);

namespace {
using Microsoft::WRL::ComPtr;

struct Params {
    float rays[4];     // left tangent, horizontal span, top tangent, vertical span
    float lens[4];     // UV per tangent unit, cos/sin of roll
    float frame[4];    // source pixel extent, half separation, menu flag
    float pointer[4];
    float hands[2][4];
    float panel[3][4];
    float optics[4];   // reserved, reserved, reconstruction, spawn overlay flag
};
static_assert(sizeof(Params) == 160, "HLSL constant layout");

constexpr char shader[] = R"hlsl(
cbuffer Projection : register(b0) {
    float4 rays, lens, frame, pointer;
    float4 hands[2];
    float4 panel[3];
    float4 optics;
};
Texture2D<float4> scene : register(t0);
Texture2D<float> depth : register(t1);
Texture2D<float4> spawnPanel : register(t2);
SamplerState filtered : register(s0);
SamplerState nearest : register(s1);
struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation float radio : TEXCOORD1;
};

// Coordinates in multiples of the back buffer's height from its upper
// right corner. The border is anchored here even on ultrawide displays.
// The SRV is sRGB, so these checks are in linear light.
float cyan(int2 pos) {
    float3 c=scene.Load(int3(pos,0)).rgb;
    float low=min(c.g,c.b);
    return max(c.g,c.b)<2.2*low ? low-c.r : 0;
}
float radioLine(float2 at,int2 normal) {
    int2 pos=int2(float2(frame.x,0)+at*frame.y);
    // Cover rasterization on either side of the fractional border.
    float peak=max(cyan(pos),max(cyan(pos-normal),cyan(pos+normal)));
    float inside=cyan(pos+normal*max(3,int(frame.y*.005)));
    return peak>.062 && peak>inside+.036 ? 1:0;
}
float hasRadio() {
    if(frame.w!=0 || pointer.z==0 || frame.x<frame.y || frame.y<320)return 0;
    // A single horizontal HUD line or a solid blue screen must not
    // trigger a crop. Test the top, bottom and right edges independently.
    float top=0,bottom=0,side=0;
    [loop] for(int i=0;i<6;++i) {
        top    += radioLine(float2(-.106-.051*i,.08425),int2(0, 1));
        bottom += radioLine(float2(-.109-.086*i,.31665),int2(0,-1));
        side   += radioLine(float2(-.0707,.107+.036*i),int2(-1,0));
    }
    return top>=4 && bottom>=4 && side>=3 ? 1:0;
}
Vertex vs(uint id : SV_VertexID) {
    Vertex o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.position = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    // Three vertices per eye. No readback and no per-pixel detection.
    o.radio = hasRadio();
    return o;
}

// The measured full disparity is in source pixels (64 mm IPD).
float residualAt(float2 uv, float scale, float offset) {
    float d = depth.SampleLevel(nearest, uv - float2(scale * offset, 0), 0);
    float disparity = d <= 1e-6 ? 6.0 : min(70.0, 0.5088 * frame.y * (1 - saturate(d)));
    return disparity - offset;
}

float eyeX(float2 uv) {
    float scale = frame.z / frame.x;
    float high = 70.0, highErr = residualAt(uv, scale, high);
    if (highErr >= 0) return uv.x - scale * high;
    // Scan front to back. Refining only the first crossing preserves
    // foreground occlusion and the original 70/64 px final bracket.
    // At nominal IPD the coarse probes are 2.19 source pixels apart.
    [loop] for (int i = 1; i <= 16; ++i) {
        float low = 70.0 - i * (70.0 / 16.0);
        float lowErr = residualAt(uv, scale, low);
        if (lowErr >= 0) {
            [unroll] for (int step = 0; step < 2; ++step) {
                float mid = (high + low) * 0.5;
                float err = residualAt(uv, scale, mid);
                if (err >= 0) {
                    low = mid;
                    lowErr = err;
                } else {
                    high = mid;
                    highErr = err;
                }
            }
            // Opposite signs bound the hit even across a depth edge.
            float hit = lerp(high, low, -highErr / (lowErr - highErr));
            return uv.x - scale * hit;
        }
        high = low;
        highErr = lowErr;
    }
    return uv.x;
}

float3 handMarkers(float2 dir,float3 rgb) {
    [unroll] for(int h=0;h<2;++h) {
        float4 m=hands[h];
        if(m.z>0) {
            float dist=length(dir-m.xy)/m.z;
            float ring=1-smoothstep(.10,.19,abs(dist-.85));
            float dotFill=1-smoothstep(.15+.45*m.w,.22+.45*m.w,dist);
            float3 color=h==0?float3(.12,.55,1):float3(1,.48,.13);
            rgb=lerp(rgb,color,.85*max(ring,dotFill));
        }
    }
    return rgb;
}

// Reconstruct the magnified part of the PC frame in linear light. Merge
// the central Catmull-Rom weights into hardware bilinear samples, omit
// the four tiny corner products and renormalize so flat colors stay flat.
float3 sceneColor(float2 src) {
    [branch] if (optics.z <= 0) return scene.SampleLevel(filtered,src,0).rgb;
    float2 f = frac(src*frame.xy - .5);
    float2 a = .5 * optics.z * f * (1-f);
    float2 uv = src + a * (2*f-1) / ((1+a)*frame.xy);
    float2 lo = src - (f+1)/frame.xy, hi = src + (2-f)/frame.xy;
    float3 c = scene.SampleLevel(filtered,uv,0).rgb;
    float3 l = scene.SampleLevel(filtered,float2(lo.x,uv.y),0).rgb;
    float3 r = scene.SampleLevel(filtered,float2(hi.x,uv.y),0).rgb;
    float3 t = scene.SampleLevel(filtered,float2(uv.x,lo.y),0).rgb;
    float3 b = scene.SampleLevel(filtered,float2(uv.x,hi.y),0).rgb;
    float2 gain = a * (1+a.yx) / (1-a.x*a.y);
    float3 detail = gain.x * (c-lerp(l,r,f.x)) + gain.y * (c-lerp(t,b,f.y));
    // Keep silhouettes and bright HUD edges inside local color bounds.
    return clamp(c + detail, min(c,min(min(l,r),min(t,b))), max(c,max(max(l,r),max(t,b))));
}

float2 panelHit(float2 dir) {
    float3 v=dir.x*panel[0].xyz+dir.y*panel[1].xyz+panel[2].xyz;
    float distance=1+panel[2].w;
    if(v.z>=-.001 || distance<=0)return float2(-10,-10);
    return float2(panel[0].w,panel[1].w)-v.xy*(distance/v.z);
}
float3 drawSpawnPanel(float2 dir,float3 rgb) {
    // Match tracking::menuHalfWidth with the overlay's 1600x900 canvas.
    float2 uv=.5+panelHit(dir)*float2(.5/(.59*(16.0/9.0)),-.5/.59);
    if(any(uv<0) || any(uv>1))return rgb;
    float4 rgba=spawnPanel.SampleLevel(filtered,uv,0);
    float3 light=pow(saturate(rgba.rgb/max(rgba.a,.0001)),2.2);
    rgb=lerp(rgb,light,rgba.a);
    if(pointer.x>=0 && rgba.a>.1) {
        float d=length((uv-pointer.xy)*float2(16.0/9.0,1));
        float ring=1-smoothstep(.0012,.0030,abs(d-.008));
        rgb=lerp(rgb,float3(.3,1,1),ring);
    }
    return rgb;
}
float4 ps(Vertex input) : SV_Target {
    float2 dir = rays.xz + input.uv * rays.yw;
    [branch] if(input.radio>0) {
        // Tangent coordinates make the image coincide for asymmetric eye
        // frusta. No source roll, world depth or hand pose affects the inset.
        float2 crop=float2(dir.x,.414-dir.y)/1.30 + float2(-.360,.200);
        bool portrait=crop.x>=-.654 && crop.y>=.120 && crop.y<=.228;
        if((crop.x>=-.586 || portrait) && crop.x<=-.066 && crop.y>=.080 && crop.y<=.320) {
            float2 sampleAt=float2(1+crop.x*frame.y/frame.x,crop.y);
            return float4(scene.SampleLevel(filtered,sampleAt,0).rgb,1);
        }
    }
    float2 ray;
    if (frame.w > 1) {
        // The front page is fixed in OpenXR LOCAL space. Intersect the
        // current eye ray with z = -1 in units of the menu distance.
        float3 v = dir.x*panel[0].xyz + dir.y*panel[1].xyz + panel[2].xyz;
        float distanceToScreen = 1 + panel[2].w;
        if (v.z >= -0.001 || distanceToScreen <= 0) return float4(handMarkers(dir,frame.w==3 ? .014 : 0),1);
        ray = float2(panel[0].w,panel[1].w) - v.xy*(distanceToScreen/v.z);
    } else {
        ray = float2(dir.x*lens.z - dir.y*lens.w, dir.x*lens.w + dir.y*lens.z);
    }
    float2 uv = 0.5 + ray * lens.xy;
    if (any(uv < 0) || any(uv > 1)) {
        float3 rgb=optics.w>0?drawSpawnPanel(dir,0):0;
        if(frame.w==3) {
            float edge=min(min(abs(uv.x),abs(uv.x-1)),min(abs(uv.y),abs(uv.y-1)));
            rgb=float3(.012,.015,.020)+float3(.019,.032,.05)*(1-smoothstep(0,.1,edge));
        }
        return float4(handMarkers(dir,rgb),1);
    }
    float2 src = uv;
    [branch] if (frame.z != 0) src.x = eyeX(uv);
    float3 rgb = sceneColor(src);
    if (frame.w == 0) {
        float2 edge = min(min(uv, 1-uv), min(src, 1-src));
        rgb *= smoothstep(0, 0.025, min(edge.x, edge.y));
    }
    if (pointer.x >= 0 && frame.w > 0 && frame.w!=3) {
        float dist = length((uv - pointer.xy) * frame.xy) / frame.y;
        float radius = 0.010;
        float width = 0.002;
        float ring = abs(dist - radius);
        rgb *= 0.15 + 0.85 * smoothstep(width, 2.5 * width, ring);
        rgb = lerp(rgb, float3(0.35, 1, 1), 1 - smoothstep(0.5 * width, 1.5 * width, ring));
    }
    if(optics.w>0)rgb=drawSpawnPanel(dir,rgb);
    return float4(handMarkers(dir,rgb), 1);
}
)hlsl";

bool ok(HRESULT result, const char* stage) {
    if (SUCCEEDED(result)) return true;
    vrLog("Stereo %s failed (0x%08x)", stage, unsigned(result));
    return false;
}

bool compile(const char* entry, const char* profile, ComPtr<ID3DBlob>& code) {
    ComPtr<ID3DBlob> errors;
    HRESULT hr = D3DCompile(shader, sizeof shader - 1, "HRVR stereo", nullptr, nullptr,
        entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
    if (FAILED(hr) && errors)
        vrLog("Stereo HLSL: %s", static_cast<const char*>(errors->GetBufferPointer()));
    return ok(hr, entry);
}

// The PC back buffer contains display-encoded RGB even when its resource
// says UNORM. Decode before filtering, then let an sRGB eye RTV encode it.
DXGI_FORMAT colorView(DXGI_FORMAT format) {
    switch (format) {
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    case DXGI_FORMAT_B8G8R8X8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_TYPELESS:
    case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8X8_UNORM_SRGB;
    case DXGI_FORMAT_R16G16B16A16_FLOAT: return format;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}

DXGI_FORMAT depthStorage(DXGI_FORMAT view) {
    switch (view) {
    case DXGI_FORMAT_R24_UNORM_X8_TYPELESS: return DXGI_FORMAT_R24G8_TYPELESS;
    case DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS: return DXGI_FORMAT_R32G8X24_TYPELESS;
    case DXGI_FORMAT_R32_FLOAT: return DXGI_FORMAT_R32_TYPELESS;
    case DXGI_FORMAT_R16_UNORM: return DXGI_FORMAT_R16_TYPELESS;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}

struct Snapshot {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    UINT width = 0, height = 0;
    DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN;

    bool prepare(ID3D11Device* device, const D3D11_TEXTURE2D_DESC& src,
                 DXGI_FORMAT storage, DXGI_FORMAT srv) {
        if (view && width == src.Width && height == src.Height && format == srv) return true;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = src.Width;
        desc.Height = src.Height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = storage;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
        vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        vd.Format = srv;
        vd.Texture2D.MipLevels = 1;
        Snapshot next;
        if (!ok(device->CreateTexture2D(&desc, nullptr, &next.texture), "snapshot") ||
            !ok(device->CreateShaderResourceView(next.texture.Get(), &vd, &next.view), "snapshot view"))
            return false;
        next.width = src.Width;
        next.height = src.Height;
        next.format = srv;
        *this = std::move(next);
        return true;
    }
};
}

struct Stereo::State {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> immediate, commands;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> linear, point;
    Snapshot color, depth;
    ComPtr<ID3D11Texture2D> spawnTexture;
    ComPtr<ID3D11ShaderResourceView> spawnView;
    bool spawnFailed=false;
    bool captured = false, stereo = false, radio = true;
    float sharpness = 0;
    int depthRecovery = 0;

    bool copyDepth(ID3D11ShaderResourceView* source) {
        if (!source) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd;
        source->GetDesc(&vd);
        DXGI_FORMAT storage = depthStorage(vd.Format);
        if (storage == DXGI_FORMAT_UNKNOWN || vd.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D ||
            vd.Texture2D.MostDetailedMip != 0) return false;
        ComPtr<ID3D11Resource> resource;
        source->GetResource(&resource);
        ComPtr<ID3D11Texture2D> texture;
        if (!resource || FAILED(resource.As(&texture))) return false;
        D3D11_TEXTURE2D_DESC desc;
        texture->GetDesc(&desc);
        // ReShade can supply a placeholder or the wrong shadow target.
        if (desc.SampleDesc.Count != 1 || desc.ArraySize != 1 || desc.Width < 2 || desc.Height < 2 ||
            std::abs(double(desc.Width) * color.height / (double(desc.Height) * color.width) - 1) > 0.05)
            return false;
        if (depth.width!=desc.Width || depth.height!=desc.Height)
            vrLog("Scene depth %ux%u, capture %ux%u",desc.Width,desc.Height,color.width,color.height);
        if (!depth.prepare(device.Get(), desc, storage, vd.Format)) return false;
        immediate->CopySubresourceRegion(depth.texture.Get(), 0, 0, 0, 0, texture.Get(), 0, nullptr);
        return true;
    }
};

Stereo::Stereo() = default;
Stereo::~Stereo() = default;

bool Stereo::init(ID3D11Device* device) {
    shutdown();
    if (!device) return false;
    auto s = std::make_unique<State>();
    s->device = device;
    s->radio = GetPrivateProfileIntW(L"VR",L"RadioInset",1,L".\\DimoboxVR.ini")!=0;
    auto percentage=[](const wchar_t* name,int fallback) {
        int n=int(GetPrivateProfileIntW(L"VR",name,fallback,L".\\DimoboxVR.ini"));
        return std::clamp(n,0,100)*.01f;
    };
    s->sharpness = percentage(L"Sharpness",40);
    device->GetImmediateContext(&s->immediate);
    if (!ok(device->CreateDeferredContext(0, &s->commands), "deferred context")) return false;
    ComPtr<ID3DBlob> vs, ps;
    if (!compile("vs", "vs_4_0", vs) || !compile("ps", "ps_4_0", ps)) return false;
    if (!ok(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &s->vs), "VS") ||
        !ok(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &s->ps), "PS"))
        return false;
    D3D11_BUFFER_DESC cb{};
    cb.ByteWidth = sizeof(Params);
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (!ok(device->CreateBuffer(&cb, nullptr, &s->constants), "parameters")) return false;
    D3D11_SAMPLER_DESC sampler{};
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxAnisotropy = 1;
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    if (!ok(device->CreateSamplerState(&sampler, &s->linear), "linear sampler")) return false;
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    if (!ok(device->CreateSamplerState(&sampler, &s->point), "point sampler")) return false;
    state_ = std::move(s);
    return true;
}

bool Stereo::capture(ID3D11Texture2D* color, ID3D11ShaderResourceView* depth) {
    if (!state_) return false;
    State& s = *state_;
    s.captured = false;
    if (!color) return false;
    D3D11_TEXTURE2D_DESC src;
    color->GetDesc(&src);
    DXGI_FORMAT view = colorView(src.Format);
    if (view == DXGI_FORMAT_UNKNOWN || src.ArraySize != 1 || src.SampleDesc.Count != 1 ||
        !s.color.prepare(s.device.Get(), src, view, view)) return false;
    s.immediate->CopySubresourceRegion(s.color.texture.Get(), 0, 0, 0, 0, color, 0, nullptr);
    // ReShade can alternate real depth and placeholders every other frame
    // during loading. Never sample stale depth. After a drop require three
    // consecutive good captures and ramp separation back in over four frames.
    if (s.copyDepth(depth)) {
        if (s.depthRecovery > 0) --s.depthRecovery;
        s.stereo = s.depthRecovery < 4;
    } else {
        if (s.stereo || s.depthRecovery) s.depthRecovery = 6;
        s.stereo = false;
    }
    s.captured = true;
    return true;
}

ID3D11Texture2D* Stereo::spawnSurface() {
    if(!state_ || state_->spawnFailed)return nullptr;
    auto& s=*state_;
    if(!s.spawnTexture) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=1600; desc.Height=900;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if(!ok(s.device->CreateTexture2D(&desc,nullptr,&s.spawnTexture),"spawn surface") ||
           !ok(s.device->CreateShaderResourceView(s.spawnTexture.Get(),nullptr,&s.spawnView),"spawn surface view")){
            s.spawnFailed=true;
            return nullptr;
        }
    }
    return s.spawnTexture.Get();
}

bool Stereo::draw(ID3D11Texture2D* dest, DXGI_FORMAT format, const EyeView& eye) {
    if (!state_ || !state_->captured || !dest) return false;
    State& s = *state_;
    D3D11_TEXTURE2D_DESC out;
    dest->GetDesc(&out);
    if (!(out.BindFlags & D3D11_BIND_RENDER_TARGET) || out.ArraySize != 1 || out.SampleDesc.Count != 1)
        return false;
    const float l = std::tan(eye.left), r = std::tan(eye.right);
    const float u = std::tan(eye.up), d = std::tan(eye.down);
    if (!(r > l && u > d) || !std::isfinite(r-l) || !std::isfinite(u-d)) return false;
    float aspect = float(s.color.width) / s.color.height;
    float halfW, halfH, roll = 0, shift = 0;
    if (eye.menu) {
        halfW = eye.cinema ? tracking::cinemaHalfWidth : tracking::menuHalfWidth(aspect,eye.spawn);
        halfH = halfW / aspect;
    } else {
        if (!(eye.vfov > 0 && eye.vfov < 180) || !std::isfinite(eye.roll)) return false;
        halfH = std::tan(eye.vfov * (3.14159265f / 360));
        halfW = halfH * aspect;
        roll = eye.roll;
        if (s.stereo && std::isfinite(eye.shift))
            shift = 0.5f * eye.shift * (1.f - s.depthRecovery * .25f);
    }
    float pixel = std::max((r-l)/out.Width, (u-d)/out.Height);
    float sourcePixels = pixel * s.color.height / (2*halfH);
    float detail = eye.menu ? 0.f : s.sharpness * std::clamp((1-sourcePixels)*8.f,0.f,1.f);
    bool pointer = eye.cursorX >= 0 && eye.cursorX <= 1 && eye.cursorY >= 0 && eye.cursorY <= 1;
    const bool spawn=eye.spawn && !eye.menu && eye.panel.active && s.spawnView;
    Params params{{l, r-l, u, d-u}, {0.5f/halfW, -0.5f/halfH, std::cos(roll), std::sin(roll)},
        {float(s.color.width),float(s.color.height),shift,eye.menu ? (eye.panel.active ? (eye.cinema?3.f:2.f) : 1.f) : 0.f},
        {pointer ? eye.cursorX : -1.f, eye.cursorY, s.radio ? 1.f : 0.f, 0},{},{},
        {0,0,detail,float(spawn)}};
    std::memcpy(params.hands,eye.hands,sizeof params.hands);
    std::memcpy(params.panel,eye.panel.basis,sizeof params.panel);
    D3D11_RENDER_TARGET_VIEW_DESC rtvDesc{};
    rtvDesc.Format = format;
    rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11RenderTargetView> target;
    if (!ok(s.device->CreateRenderTargetView(dest, &rtvDesc, &target), "eye view")) return false;

    ID3D11DeviceContext* ctx = s.commands.Get();
    D3D11_VIEWPORT viewport{0, 0, float(out.Width), float(out.Height), 0, 1};
    ID3D11ShaderResourceView* inputs[]{s.color.view.Get(), shift ? s.depth.view.Get() : nullptr, spawn?s.spawnView.Get():nullptr};
    ID3D11SamplerState* samplers[]{s.linear.Get(), s.point.Get()};
    ctx->UpdateSubresource(s.constants.Get(), 0, nullptr, &params, 0, 0);
    ctx->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
    ctx->RSSetViewports(1, &viewport);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(s.vs.Get(), nullptr, 0);
    ctx->VSSetShaderResources(0, 1, inputs);
    ctx->VSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    ctx->PSSetShader(s.ps.Get(), nullptr, 0);
    ctx->PSSetShaderResources(0, 3, inputs);
    ctx->PSSetSamplers(0, 2, samplers);
    ctx->PSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    ctx->Draw(3, 0);
    ComPtr<ID3D11CommandList> list;
    if (!ok(ctx->FinishCommandList(FALSE, &list), "finish eye")) return false;
    s.immediate->ExecuteCommandList(list.Get(), TRUE);
    return true;
}

void Stereo::shutdown() { state_.reset(); }
bool Stereo::hasDepth() const { return state_ && state_->captured && state_->stereo; }
