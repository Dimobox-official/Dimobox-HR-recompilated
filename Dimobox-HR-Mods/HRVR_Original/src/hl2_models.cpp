// GPU version of HRMOD_port's local_view.inc HVM1/HVA1 path.
// Uses the player's existing view pack. No Valve assets are embedded here.
#include "hl2_models.hpp"
#include "hero.hpp"
#include "motion.hpp"
#include "archive.h"
#include "dds.h"
#include "tracking.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

extern void vrLog(const char*, ...);

namespace {
using Microsoft::WRL::ComPtr;
using tracking::Vec;
Vec operator+(Vec a,Vec b){ return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Vec operator-(Vec a,Vec b){ return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec operator*(Vec v,float k){ return {v.x*k,v.y*k,v.z*k}; }
Vec point(const VrPose& p){return {p.p[0],p.p[1],p.p[2]};}
constexpr unsigned maxBones=128, maxVerts=160000;
constexpr int count=13;
enum { Crowbar=9, Stun=12, Slam=13 };

// HVA bind positions in the local pack's Source units. Each weapon's root
// is its rigid receiver, not the wrist bone animated by the PC camera.
struct Profile {
    const char* name;
    unsigned arms,root;
    Vec grip,tip;
    float scale;
};
constexpr Profile profile[count+1]={
    {},
    {"pistol",    0,35, {-5.70f,-24.4f,56.6f}, {-5.70f,-32.55f,59.42f},.023f},
    {"357",       0,20, {-5.62f,-22.3f,59.3f}, {-5.62f,-34.30f,63.15f},.023f},
    {"smg1",      1,24, {-8.36f,-24.5f,57.4f}, {-8.36f,-39.72f,61.78f},.022f},
    {"ar2",       1, 0, {-5.90f,-15.3f,57.1f}, {-5.90f,-38.37f,61.73f},.023f},
    {"shotgun",   1,24, {-9.84f,-33.5f,59.3f}, {-9.84f,-66.55f,62.24f},.023f},
    {"crossbow",  1,24, {-7.05f,-19.5f,58.4f}, {-7.05f,-44.68f,61.64f},.023f},
    {"rpg",       1, 0, {-16.3f,-33.f,55.8f},  {-16.9f,-51.94f,64.87f},.019f},
    {"grenade",   0,43, {-4.60f,-27.9f,55.8f}, {-4.60f,-27.9f,55.8f}, .019f},
    {"crowbar",   1, 8, {-5.74f,-51.9f,55.6f}, {-5.74f,-58.3f,76.24f},.0254f},
    {"physcannon",1, 0, {-11.f,-30.7f,51.9f},  {-11.f,-69.62f,55.40f},.018f},
    {"bugbait",   0,24, {-4.60f,-26.4f,60.9f}, {-4.60f,-26.4f,60.9f}, .023f},
    {"stunstick", 0, 8, {-5.72f,-51.9f,56.1f}, {-5.72f,-51.9f,73.21f},.0254f},
    {"slam",      1,45, {-0.20f,-21.5f,62.5f}, {-0.20f,-21.5f,62.5f}, .023f}
};
bool melee(int id){return id==Crowbar || id==Stun;}

struct Reader {
    std::vector<uint8_t> bytes;
    size_t cursor=0;
    bool open(const Archives& a,const std::string& path,const char* magic) {
        int fd=-1;
        uint64_t base=0,size=0;
        if(!a.locate(path,fd,base,size) || size<8 || size>(64u<<20) ||
           !a.read(path,bytes) || std::memcmp(bytes.data(),magic,4)) return false;
        cursor=4;
        return true;
    }
    const uint8_t* take(size_t n) {
        if(n>bytes.size()-cursor) return nullptr;
        const auto* p=bytes.data()+cursor;
        cursor+=n;
        return p;
    }
    template<class T> bool read(T& out) {
        auto* p=take(sizeof(T));
        if(!p) return false;
        std::memcpy(&out,p,sizeof(T));
        return true;
    }
    bool done() const {return cursor==bytes.size();}
};
struct Bind {
    float p[3],n[3];
    uint8_t joint[4];
    float weight[3];
};
struct Vertex {
    Bind skin;
    float uv[2];
};
static_assert(sizeof(Bind)==40 && sizeof(Vertex)==48);
struct Bone { float row[3][4]; };
static_assert(sizeof(Bone)==48);
struct Clip {
    float fps=0;
    unsigned frames=0;
    std::vector<Bone> pose;
    float duration() const {return frames>1?(frames-1)/fps:0;}
};
struct Part {
    ComPtr<ID3D11ShaderResourceView> map;
    UINT first=0,vertices=0,kind=0;
};
struct JointPose {
    Vec delta{};
    float q[4]={0,0,0,1};
    Vec rotate(Vec p)const{
        VrPose v{};std::memcpy(v.q,q,sizeof q);
        return tracking::rotate(v,p);
    }
};
static_assert(sizeof(JointPose)==28);
struct Track {
    float fps=0;
    std::vector<std::array<JointPose,3>> frame;
    float duration()const{return frame.size()>1?(frame.size()-1)/fps:0;}
    bool load(std::ifstream& f){
        unsigned n=0;if(!f.read((char*)&n,4)||n>256||!f.read((char*)&fps,4))return false;
        if(!n)return true;
        if(!(fps>=1 && fps<=240))return false;
        frame.resize(n);
        if(!f.read((char*)frame.data(),sizeof(frame[0])*n))return false;
        for(auto& row:frame)for(auto& part:row){
            auto& d=part.delta;
            if(!(std::abs(d.x)<3 && std::abs(d.y)<3 && std::abs(d.z)<3))return false;
            float norm=0;for(float x:part.q)norm+=x*x;
            if(!(norm>.99f && norm<1.01f))return false;
        }
        return true;
    }
    JointPose get(float progress,int part=0,float strength=1)const{
        if(frame.empty())return {};
        float pos=std::clamp(progress,0.f,1.f)*(frame.size()-1);
        auto& a=frame[size_t(pos)][part];auto& b=frame[std::min(size_t(pos)+1,frame.size()-1)][part];
        float f=pos-int(pos),dot=0,norm=0;
        for(int i=0;i<4;i++)dot+=a.q[i]*b.q[i];
        JointPose result;result.delta=(a.delta*(1-f)+b.delta*f)*strength;
        for(int i=0;i<4;i++){
            float v=a.q[i]*(1-f)+b.q[i]*(dot<0?-f:f);
            result.q[i]=v*strength+(i==3?(a.q[3]<0?-1.f:1.f)*(1-strength):0);
            norm+=result.q[i]*result.q[i];
        }
        if(norm<1.e-6f)return {};
        for(float& x:result.q)x/=std::sqrt(norm);
        return result;
    }
};
struct Gun {
    ComPtr<ID3D11Buffer> vertices;
    std::vector<Part> parts;
    unsigned bones=0;
    Clip idle,fire,reload,draw;
    Track motion[7]; // fire, sprint, tactical/empty reload, raise, sprint in/out
};
struct Transform {
    Vec x;float linear;
    Vec y;float flat;
    Vec z;float heat;
    Vec origin;float blue;
    Vec tip;float size;
    float lever[4];
};

bool upload(ID3D11Device* device,const uint8_t* rgba,UINT w,UINT h,
            ComPtr<ID3D11ShaderResourceView>& map) {
    D3D11_TEXTURE2D_DESC t{};
    t.Width=w;t.Height=h;t.ArraySize=t.SampleDesc.Count=1;
    t.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    t.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> texture;
    if(FAILED(device->CreateTexture2D(&t,nullptr,&texture)) ||
       FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&map))) return false;
    ComPtr<ID3D11DeviceContext> ctx;
    device->GetImmediateContext(&ctx);
    ctx->UpdateSubresource(texture.Get(),0,nullptr,rgba,w*4,0);
    ctx->GenerateMips(map.Get());
    return true;
}
bool load(ID3D11Device* device,const Archives& a,Gun& gun,const Profile& spec,
          ComPtr<ID3D11ShaderResourceView>& armMap) {
    Reader in;
    std::string base=std::string("data/local/hl2/")+spec.name;
    uint32_t surfaces;
    if(!in.open(a,base+".hvm","HVM1") || !in.read(surfaces) || surfaces>64 || spec.arms>=surfaces) return false;
    std::vector<Vertex> vertices;
    size_t pixels=0;
    for(unsigned i=0;i<surfaces;++i) {
        uint32_t n,w,h;
        if(!in.read(n)||!in.read(w)||!in.read(h)||!n||n%3||n>maxVerts-vertices.size()||
           !w||!h||w>4096||h>4096||(pixels+=w*h)>4u*1024*1024) return false;
        auto* texels=in.take(size_t(w)*h*4);
        auto* model=in.take(n*32);
        if(!texels||!model) return false;
        Part part;
        part.first=UINT(vertices.size());part.vertices=n;
        vertices.resize(vertices.size()+n);
        for(unsigned j=0;j<n;++j) {
            auto& v=vertices[part.first+j];
            std::memcpy(v.uv,model+j*32+24,8);
            for(float uv:v.uv) if(!(std::abs(uv)<1.e5f)) return false;
        }
        // The pack repeats the same 512x512 arm texture in every viewmodel.
        if(i==spec.arms && armMap) part.map=armMap;
        else {
            if(!upload(device,texels,w,h,part.map)) return false;
            if(i==spec.arms) armMap=part.map;
        }
        gun.parts.push_back(std::move(part));
    }
    uint32_t n,tracks;
    if(!in.done() || !in.open(a,base+".hva","HVA1") || !in.read(gun.bones) ||
       gun.bones<=spec.root || gun.bones>maxBones || !in.read(n) || n!=vertices.size() ||
       !in.read(tracks) || !tracks || tracks>32) return false;
    for(auto& v:vertices) {
        auto& b=v.skin;
        if(!in.read(b)) return false;
        float sum=0;
        for(int j=0;j<3;++j) {
            if(b.joint[j]>=gun.bones || !(b.weight[j]>=0.f && b.weight[j]<=1.001f) ||
               !(std::abs(b.p[j])<1.e5f && std::abs(b.n[j])<1.e5f)) return false;
            sum+=b.weight[j];
        }
        if(std::abs(sum-1.f)>.001f) return false;
    }
    for(unsigned i=0;i<tracks;++i) {
        char name[16];
        uint32_t frames;
        float fps;
        if(!in.read(name)||!name[0]||name[15]||!in.read(frames)||!frames||frames>2048||
           !in.read(fps)||!(fps>0&&fps<=240)) return false;
        size_t len=size_t(frames)*gun.bones;
        auto* poses=in.take(sizeof(Bone)*len);
        if(!poses) return false;
        Clip* clip=!std::strcmp(name,"idle")?&gun.idle:!std::strcmp(name,"fire")?&gun.fire:
                   !std::strcmp(name,"reload")?&gun.reload:!std::strcmp(name,"draw")?&gun.draw:nullptr;
        if(!clip) continue;
        if(clip->frames) return false;
        clip->fps=fps;clip->frames=frames;
        clip->pose.resize(len);
        std::memcpy(clip->pose.data(),poses,len*sizeof(Bone));
        for(auto& transform:clip->pose) for(auto& row:transform.row) for(float v:row)
            if(!(std::abs(v)<1.e5f)) return false;
    }
    if(!in.done() || !gun.idle.frames || !gun.fire.frames) return false;
    D3D11_BUFFER_DESC b{};
    b.ByteWidth=UINT(sizeof(Vertex)*vertices.size());
    b.Usage=D3D11_USAGE_IMMUTABLE;b.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{vertices.data(),0,0};
    return SUCCEEDED(device->CreateBuffer(&b,&data,&gun.vertices));
}

// Each local VR weapon is a bounded group of rigid parts. Keep VTF BC1/3
// blocks compressed on the GPU and share the same maps with the spare item.
bool rigMesh(ID3D11Device* device,Reader& in,Gun& gun,VrGunRig& rig,int id,int iwVersion=0) {
    for(Vec* p:{&rig.tip,&rig.port,&rig.slide,&rig.front}){
        if(!in.read(*p) || !(std::abs(p->x)<2 && std::abs(p->y)<2 && std::abs(p->z)<2))return false;
    }
    unsigned nt=0,np=0,mask=0;
    if(!in.read(nt)||!nt||nt>24||!in.read(np)||!np||np>96)return false;
    std::vector<ComPtr<ID3D11ShaderResourceView>> maps(nt);
    for(auto& map:maps) {
        D3D11_TEXTURE2D_DESC d{};
        unsigned fmt;
        if(!in.read(d.Width)||!in.read(d.Height)||!in.read(fmt)||!d.Width||!d.Height||
           d.Width>4096||d.Height>4096||d.Width%4||d.Height%4)return false;
        switch(fmt){
            case 0:d.Format=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;break;
            case 12:d.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;break;
            case 13:d.Format=DXGI_FORMAT_BC1_UNORM_SRGB;break;
            case 15:d.Format=DXGI_FORMAT_BC3_UNORM_SRGB;break;
            default:return false;
        }
        d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
        D3D11_SUBRESOURCE_DATA init[11]{};
        if(iwVersion==4 && (!in.read(d.MipLevels) || !d.MipLevels || d.MipLevels>11 || fmt<13))return false;
        for(UINT level=0;level<d.MipLevels;++level){
            UINT w=d.Width>>level,h=d.Height>>level;
            if(w<4 || h<4 || w%4 || h%4)return false;
            UINT pitch=fmt<13?w*4:w*(fmt==13?2:4);
            auto pixels=in.take(pitch*(fmt<13?h:h/4));
            if(!pixels)return false;
            init[level]={pixels,pitch,0};
        }
        d.BindFlags=D3D11_BIND_SHADER_RESOURCE;d.Usage=D3D11_USAGE_IMMUTABLE;
        ComPtr<ID3D11Texture2D> texture;
        if(FAILED(device->CreateTexture2D(&d,init,&texture)) ||
           FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&map)))return false;
    }
    std::vector<Vertex> vertices;
    for(unsigned i=0;i<np;i++){
        Part part;
        unsigned map;
        if(!in.read(part.kind)||part.kind>(id==12?11u:6u)||!in.read(map)||map>=nt||!in.read(part.vertices)||
           !part.vertices||part.vertices%3||part.vertices>maxVerts-vertices.size())return false;
        mask|=1u<<part.kind;
        part.first=UINT(vertices.size());part.map=maps[map];
        for(unsigned j=0;j<part.vertices;j++){
            Vertex v{};
            if(!in.read(v.skin.p)||!in.read(v.skin.n)||!in.read(v.uv))return false;
            for(float x:v.skin.p)if(!(std::abs(x)<3))return false;
            for(float x:v.skin.n)if(!(std::abs(x)<2))return false;
            for(float x:v.uv)if(!(std::abs(x)<10000))return false;
            // Legacy IW53 caches contain the original V,U pair.
            if(iwVersion==3)std::swap(v.uv[0],v.uv[1]);
            v.skin.joint[3]=255;
            v.skin.weight[0]=1;
            vertices.push_back(v);
        }
        gun.parts.push_back(part);
    }
    if(!in.done() || (id==12?mask!=0xf80:!(mask&1)) || (id<=7 && !(mask&8)) ||
       ((id==1 || id==3 || id==5) && !(mask&4)))return false;
    D3D11_BUFFER_DESC b{};b.ByteWidth=UINT(sizeof(Vertex)*vertices.size());
    b.Usage=D3D11_USAGE_IMMUTABLE;b.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{vertices.data(),0,0};
    rig.ready=SUCCEEDED(device->CreateBuffer(&b,&data,&gun.vertices));
    return rig.ready;
}

bool loadTool(ID3D11Device* device,const Archives& a,Gun& gun,int id){
    Reader in; unsigned parts=0;
    const char* path=id==3?"data/dimobox/phys.dms":id==1?"data/dimobox/gmod/phys.dms":"data/dimobox/gmod/tool.dms";
    if(!a.read(path,in.bytes)||in.bytes.size()<8||in.bytes.size()>(24u<<20)||std::memcmp(in.bytes.data(),"DMS1",4))return false;
    in.cursor=4;
    if(!in.read(parts)||parts!=(id==3?1u:id==1?2u:5u))return false;
    std::vector<Vertex> vertices;
    for(unsigned i=0;i<parts;i++){
        unsigned n=0,size=0;
        if(!in.read(n)||!in.read(size)||!n||n%3||n>maxVerts-vertices.size()||size<128||size>(8u<<20))return false;
        Part part;part.first=UINT(vertices.size());part.vertices=n;
        for(unsigned j=0;j<n;j++){
            float v[8]; if(!in.read(v))return false;
            for(float q:v)if(!(std::abs(q)<1000.f))return false;
            if(id==3){
                // GMod w_physics, skin 1. Place the handle at the Touch grip.
                v[0]*=-.0234f;v[1]*=-.0234f;v[2]=(v[2]+2.f)*.0234f;
                v[3]=-v[3];v[4]=-v[4];
            }
            Vertex out{};
            std::memcpy(out.skin.p,v,12);std::memcpy(out.skin.n,v+3,12);std::memcpy(out.uv,v+6,8);
            out.skin.weight[0]=1;vertices.push_back(out);
        }
        auto p=in.take(size);Image img;
        if(!p || !decodeDDS(std::vector<uint8_t>(p,p+size),img,2048))return false;
        for(size_t j=3;j<img.rgba.size();j+=4)img.rgba[j]=255;
        if(!upload(device,img.rgba.data(),img.w,img.h,part.map))return false;
        gun.parts.push_back(std::move(part));
    }
    if(!in.done())return false;
    gun.bones=gun.idle.frames=1;gun.idle.fps=1;gun.idle.pose.resize(1);
    for(int k=0;k<3;k++)gun.idle.pose[0].row[k][k]=1;
    D3D11_BUFFER_DESC b{};b.ByteWidth=UINT(sizeof(Vertex)*vertices.size());
    b.Usage=D3D11_USAGE_IMMUTABLE;b.BindFlags=D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{vertices.data(),0,0};
    return SUCCEEDED(device->CreateBuffer(&b,&data,&gun.vertices));
}

Bone lerp(const Bone& a,const Bone& b,float k) {
    Bone out;
    for(int r=0;r<3;++r) for(int c=0;c<4;++c)
        out.row[r][c]=a.row[r][c]+(b.row[r][c]-a.row[r][c])*k;
    return out;
}
// Remove the first-person camera's baked movement before interpolation.
// The receiver stays rigidly on the controller, but slides, shells and
// magazines retain their animation relative to the receiver in both eyes.
Bone relative(const Bone& b,const Bone& root) {
    Bone out{};
    for(int r=0;r<3;++r) for(int c=0;c<4;++c) for(int i=0;i<3;++i)
        out.row[r][c]+=root.row[i][r]*(b.row[i][c]-(c==3?root.row[i][3]:0.f));
    return out;
}
void sample(const Clip& clip,unsigned n,float frame,unsigned anchor,bool flat,Bone* out) {
    const unsigned start=std::min(unsigned(frame),clip.frames-1);
    auto* a=&clip.pose[n*start];
    auto* b=&clip.pose[n*std::min(start+1,clip.frames-1)];
    for(unsigned i=0;i<n;++i) {
        if(flat) out[i]=lerp(a[i],b[i],frame-start);
        else out[i]=lerp(relative(a[i],a[anchor]),relative(b[i],b[anchor]),frame-start);
    }
}
Vec apply(const Bone& b,Vec v) {
    auto mul=[&](int r) {
        auto* p=b.row[r];
        return p[0]*v.x+p[1]*v.y+p[2]*v.z+p[3];
    };
    return {mul(0),mul(1),mul(2)};
}

constexpr char shader[]=R"hlsl(
cbuffer Camera : register(b0) {
    float3 eye; float mx;
    float3 right; float my;
    float3 up; float bx;
    float3 forward; float by;
}
cbuffer Model : register(b1) {
    float3 X; float isLinear;
    float3 Y; float flatMode;
    float3 Z; float heat;
    float3 origin; float blue;
    float3 tip; float size;
    float4 lever;
}
cbuffer Skin : register(b2) { row_major float3x4 bone[128]; }
struct Varying {
    float4 clip : SV_Position;
    float3 normal : TEXCOORD0;
    float3 q : TEXCOORD1;
    float2 uv : TEXCOORD2;
    nointerpolation uint rig : TEXCOORD3;
};
float4 project(float3 q) {
    float d=dot(q,forward);
    return float4(mx*dot(q,right)+d*bx,my*dot(q,up)+d*by,d-lerp(.03,.01524,flatMode),d);
}
Varying vs(float3 vertexPos:POSITION,float3 n:NORMAL,uint4 j:BLENDINDICES,float3 weights:BLENDWEIGHT,float2 uv:TEXCOORD0) {
    float3x4 m=bone[j.x]*weights.x+bone[j.y]*weights.y+bone[j.z]*weights.z;
    float3 p=mul(m,float4(vertexPos,1));
    float3 norm=mul(m,float4(n,0));
    // Only the side bracket moves. Its local -X axis points outwards
    // on both rigs. GMod uses +Y for the barrel and HLVR uses -Z.
    if(lever.x>0 && p.x<-.15){
        float reach=lever.y>0?p.y:-p.z;
        if(abs(reach-lever.z)<.06){
            float s,c;sincos(lever.x*smoothstep(.15,.17,-p.x),s,c);
            float2 d=float2(p.x+.15,reach-lever.z);
            float2 v=float2(norm.x,lever.y>0?norm.y:-norm.z);
            p.x=c*d.x-s*d.y-.15;
            reach=s*d.x+c*d.y+lever.z;
            norm.x=c*v.x-s*v.y;
            float along=s*v.x+c*v.y;
            if(lever.y>0){p.y=reach;norm.y=along;}
            else {p.z=-reach;norm.z=-along;}
        }
    }
    Varying o;
    o.q=origin-eye+X*p.x+Y*p.y+Z*p.z;
    o.clip=project(o.q);
    o.uv=uv;o.rig=j.w;
    o.normal=X*norm.x+Y*norm.y+Z*norm.z;
    return o;
}
Texture2D base:register(t0);
SamplerState detail:register(s0);
float3 flashColor() {return lerp(float3(1,.44,.11),float3(.27,.75,1),blue);}
float3 encode(float3 rgb) {return isLinear>.5 ? rgb : pow(saturate(rgb),1.0/2.2);}
Texture2D<float4> roomLight:register(t7);
float4 ps(Varying i):SV_Target {
    float4 paint=base.Sample(detail,i.uv);
    if(i.rig!=255)clip(paint.a-.5);
    float3 n=normalize(i.normal);
    float3 view=normalize(-i.q);
    float3 light=normalize(float3(-.31,.86,.48));
    float facing=saturate(dot(view,n)), nl=saturate(dot(n,light));
    float gloss=pow(saturate(dot(n,normalize(light+view))),27);
    float3 rgb=paint.rgb*(.62+.77*nl+.43*facing)+.065*gloss+.022*pow(1-facing,3);
        float4 roomTint=roomLight.Load(int3(0,0,0));
        if(roomTint.a>.5)rgb*=roomTint.rgb;
    float3 toFlash=tip-eye-i.q;
    rgb+=paint.rgb*flashColor()*heat*(1.9/(1+32*dot(toFlash,toFlash)));
    return float4(encode(rgb),1);
}
Varying fxVS(uint id : SV_VertexID) {
    Varying o;
    float2 uv=float2((id<<1)&2,id&2)*2-1;
    o.q=tip-eye+(right*uv.x+up*uv.y)*size;
    o.clip=project(o.q);
    o.uv=uv;
    o.normal=0;o.rig=0;
    return o;
}
float4 fxPS(Varying i):SV_Target {
    float2 p=i.uv;
    float r=dot(p,p);
    clip(1-r);
    float rays=abs(p.x*p.y)*10;
    float a=heat*(.69*pow(1-r,4)+.47*max(0.,1-rays)*(1-r)+exp(-24*r));
    float3 color=lerp(flashColor(),float3(1,1,.93),exp(-19*r));
    return float4(encode(a*color),0);
}
)hlsl";
bool compile(const char* name,const char* profile,ComPtr<ID3DBlob>& code) {
    ComPtr<ID3DBlob> errors;
    auto hr=D3DCompile(shader,sizeof shader-1,"HVM1",nullptr,nullptr,name,profile,
                       D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
    if(FAILED(hr)&&errors) vrLog("HVM shader: %s",static_cast<const char*>(errors->GetBufferPointer()));
    return SUCCEEDED(hr);
}
} // namespace

struct Hl2Models::State {
    Gun guns[count+1],tools[3],vr[12],iw[iw5::size],fittings;
    ComPtr<ID3D11VertexShader> vs,flashVS;
    ComPtr<ID3D11PixelShader> ps,flashPS;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> transform,skin;
    ComPtr<ID3D11SamplerState> filter;
    ComPtr<ID3D11DepthStencilState> readOnly;
    ComPtr<ID3D11BlendState> add;
    std::array<Bone,maxBones> pose{};
    int previousId=0;
    bool tracking=false;
    uint64_t last=0;
    float lagX=0,lagY=0,lastYaw=0,lastPitch=0,phase=0,speed=0,drawAge=0;
    void update(const GloveInfo& info,uint64_t now) {
        const int selected=info.selectedId?info.selectedId:info.hl2Weapon;
        bool change=previousId!=selected || now<last || now-last>500;
        float dt=change?0:float(now-last)*.001f;
        last=now;
        if(change) {
            // Suppress a delayed deploy animation when re-entering the game.
            drawAge=previousId && previousId!=selected?0:10;
            tracking=false;
            previousId=selected;
            lagX=lagY=phase=speed=0;
        }
        drawAge+=dt;
        if(info.reloadProgress>=0 || info.shotAge<.5f) drawAge=10;
        if(!info.flat) return;
        const float k=1.f-std::exp(-7.f*dt);
        speed+=(std::clamp(info.hl2Speed,0.f,1.f)-speed)*k;
        phase+=dt*(5+7*speed);
        const float yaw=info.hl2Yaw/tracking::deg,pitch=info.hl2Pitch/tracking::deg;
        if(tracking) {
            const float decay=std::exp(-9.f*dt);
            lagX=std::clamp(lagX*decay+std::remainder(yaw-lastYaw,6.2831853f),-.15f,.15f);
            lagY=std::clamp(lagY*decay+pitch-lastPitch,-.15f,.15f);
        }
        tracking=true;lastYaw=yaw;lastPitch=pitch;
    }
};
Hl2Models::Hl2Models()=default;
Hl2Models::~Hl2Models()=default;

bool Hl2Models::init(ID3D11Device* device,const char* dir) {
    state_.reset();
    for(auto& rig:vrRigs)rig={};
    if(!device || !dir) return false;
    Archives a;
    bool arsenal=a.mountExtra(std::string(dir)+"/pc_arch_hl2view.bin");
    bool tools=a.mountExtra(std::string(dir)+"/pc_arch_dimobox_gmtools.bin");
    if(!tools && !arsenal)return false;
    auto s=std::make_unique<State>();
    ComPtr<ID3D11ShaderResourceView> armMap;
    int loaded=0;
    for(int id=1;arsenal && id<=count;++id) {
        Gun data;
        if(!load(device,a,data,profile[id],armMap)) {
            vrLog("HL2: invalid or missing model %s",profile[id].name);
            continue;
        }
        ++loaded;
        s->guns[id]=std::move(data);
    }
    int imported=0;
    for(int i=1;tools && i<=2;i++)if(loadTool(device,a,s->tools[i-1],i))++imported;
    if(tools && a.mountExtra(std::string(dir)+"/pc_arch_dimobox_models.bin") &&
        loadTool(device,a,s->tools[2],3))vrLog("GMod: full physgun mesh for VR");
    vrLog("GMod: %d/2 local tools with hands",imported);
    if(!loaded && !imported) return false;
    D3D11_BUFFER_DESC b{};b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    b.ByteWidth=sizeof(Transform);
    if(FAILED(device->CreateBuffer(&b,nullptr,&s->transform))) return false;
    b.ByteWidth=sizeof(s->pose);
    if(FAILED(device->CreateBuffer(&b,nullptr,&s->skin))) return false;
    ComPtr<ID3DBlob> vs,ps,fxVS,fxPS;
    if(!compile("vs","vs_4_0",vs)||!compile("ps","ps_4_0",ps)||
       !compile("fxVS","vs_4_0",fxVS)||!compile("fxPS","ps_4_0",fxPS)) return false;
    D3D11_INPUT_ELEMENT_DESC format[]={
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"BLENDINDICES",0,DXGI_FORMAT_R8G8B8A8_UINT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"BLENDWEIGHT",0,DXGI_FORMAT_R32G32B32_FLOAT,0,28,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,40,D3D11_INPUT_PER_VERTEX_DATA,0}};
    if(FAILED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&s->vs))||
       FAILED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&s->ps))||
       FAILED(device->CreateVertexShader(fxVS->GetBufferPointer(),fxVS->GetBufferSize(),nullptr,&s->flashVS))||
       FAILED(device->CreatePixelShader(fxPS->GetBufferPointer(),fxPS->GetBufferSize(),nullptr,&s->flashPS))||
       FAILED(device->CreateInputLayout(format,5,vs->GetBufferPointer(),vs->GetBufferSize(),&s->layout))) return false;
    D3D11_SAMPLER_DESC samp{};
    samp.AddressU=samp.AddressV=samp.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
    samp.Filter=D3D11_FILTER_ANISOTROPIC;samp.MaxAnisotropy=16;
    samp.MaxLOD=D3D11_FLOAT32_MAX;samp.MipLODBias=-.25f;
    samp.ComparisonFunc=D3D11_COMPARISON_NEVER;
    D3D11_BLEND_DESC blend{};
    auto& rt=blend.RenderTarget[0];
    rt.BlendEnable=true;rt.SrcBlend=rt.DestBlend=rt.DestBlendAlpha=D3D11_BLEND_ONE;
    rt.SrcBlendAlpha=D3D11_BLEND_ZERO;
    rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable=true;depth.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
    depth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
    if(FAILED(device->CreateSamplerState(&samp,&s->filter))||
       FAILED(device->CreateBlendState(&blend,&s->add))||
       FAILED(device->CreateDepthStencilState(&depth,&s->readOnly))) return false;
    vrLog("HL2: %d/13 local HVM1 models with HVA1 motion",loaded);
    state_=std::move(s);
    iw5::ready=loadIW5(device,dir);
    return true;
}
bool Hl2Models::loadIW5(ID3D11Device* device,const char* dir){
    if(!state_||!device)return false;
    std::ifstream input(std::string(dir)+"/dimobox_iw51.dat",std::ios::binary);
    char magic[4];unsigned count=0;
    if(!input.read(magic,4)||std::memcmp(magic,"IW5",3)||(magic[3]!='3' && magic[3]!='4')||
       !input.read((char*)&count,4)||count!=iw5::size)return false;
    const int version=magic[3]-'0';
    unsigned bytes=0;
    if(!input.read((char*)&bytes,4)||!bytes||bytes>(12u<<20))return false;
    Reader extra;extra.bytes.resize(bytes);VrGunRig mount{};
    if(!input.read((char*)extra.bytes.data(),bytes)||!rigMesh(device,extra,state_->fittings,mount,12,version))return false;
    for(unsigned i=0;i<count;i++){
        auto& item=iw5::items[i];
        char tag[8]{};unsigned model=0,cap=0,n=0;
        float events[4];
        if(!input.read(tag,8)||tag[7]||item.tag!=std::wstring(tag,tag+std::strlen(tag))||
           !input.read((char*)&model,4)||model!=item.model||
           !input.read((char*)&cap,4)||cap!=item.capacity||
           !input.read((char*)events,16)||!(events[0]>.1f && events[0]<10.f &&
            0<events[1] && events[1]<events[2] && events[2]<events[3] && events[3]<1) ||
           !input.read((char*)rails[i],sizeof(rails[i]))||
           !input.read((char*)&n,4)||!n||n>16777216)return false;
        for(auto point:rails[i])if(!(std::abs(point.x)<1 && std::abs(point.y)<1 && std::abs(point.z)<1))return false;
        Reader in;in.bytes.resize(n);
        if(!input.read((char*)in.bytes.data(),n) ||
           !rigMesh(device,in,state_->iw[i],mwRigs[i],model,version))return false;
        for(int j=0;j<3;j++)item.mark[j]=events[j+1];
        for(auto& wav:item.audio){
            if(!input.read((char*)&n,4)||n<44||n>1048576)return false;
            wav.resize(n);
            if(!input.read((char*)wav.data(),n))return false;
        }
        for(auto& clip:state_->iw[i].motion)if(!clip.load(input))return false;
    }
    if(input.peek()!=std::char_traits<char>::eof())return false;
    vrLog("IW5: %u viewmodels, physical magazines, slides and local sound banks",count);
    return true;
}
bool Hl2Models::loadRigs(ID3D11Device* device,const char* dir) {
    if(!state_ || !device)return false;
    std::ifstream file(std::string(dir)+"/dimobox_hlvr2.dat",std::ios::binary);
    if(!file)file.open(std::string(dir)+"/dimobox_hlvr1.dat",std::ios::binary);
    char tag[4];
    if(!file.read(tag,4)||std::memcmp(tag,"HRV1",4))return false;
    Gun guns[12];
    VrGunRig rigs[12];
    for(int id=1;id<=11;id++){
        uint32_t n=0;
        if(!file.read(reinterpret_cast<char*>(&n),4)||n<56||n>(64u<<20))return false;
        Reader in;
        in.bytes.resize(n);
        if(!file.read(reinterpret_cast<char*>(in.bytes.data()),n)||!rigMesh(device,in,guns[id],rigs[id],id)){
            vrLog("HLVR: rejected rig %d, using standard pack",id);
            return false;
        }
    }
    if(file.peek()!=std::char_traits<char>::eof())return false;
    for(int i=1;i<=11;i++){
        state_->vr[i]=std::move(guns[i]);
        vrRigs[i]=rigs[i];
    }
    vrLog("HLVR: 11 tracked models and 7 loading systems ready");
    return true;
}
bool Hl2Models::hasTool(int id) const {
    return state_ && id>=1 && id<=3 && state_->tools[id-1].vertices;
}
bool Hl2Models::has(int id) const {
    return state_ && id>=1 && id<=count && state_->guns[id].vertices;
}
float Hl2Models::muzzle(int id) {
    if(id<1||id>count) return 0.f;
    auto& p=profile[id];
    return p.scale*(melee(id)?p.tip.z-p.grip.z:p.grip.y-p.tip.y);
}
tracking::Vec Hl2Models::laserOffset(int id) {
    if(id<1 || id>count || melee(id))return {};
    if(id<=11 && vrRigs[id].ready)return vrRigs[id].tip;
    const auto& p=profile[id];
    const auto tip=p.tip-p.grip;
    if(tip.y>=-.01f)return {}; // throwable or hand-held charge
    return {-tip.x*p.scale,tip.z*p.scale,tip.y*p.scale};
}

void Hl2Models::draw(ID3D11DeviceContext* ctx,const VrFrame& f,const GloveInfo& info,bool srgb,Hero* flatHands) {
    const int toolId=info.selectedId==WeaponCatalog::physgun ? (!info.flat && hasTool(3)?3:1) : info.flat?info.sandboxTool:0;
    const bool tool=hasTool(toolId);
    const int id=tool?0:info.hl2Weapon;
    if(!ctx || (!tool && !has(id)) || info.terminal || unsigned(info.mainHand)>1) return;
    const auto& hand=f.hand[info.mainHand];
    if(!info.flat && !hand.grip.ok) return;
    auto& s=*state_;
    const bool mw=!tool && iw5::ready && iw5::valid(info.selectedId) && s.iw[info.selectedId-iw5::first].vertices;
    const bool rig=mw || (!info.flat && id>=1 && id<=11 && s.vr[id].vertices);
    auto& gun=mw?s.iw[info.selectedId-iw5::first]:tool?s.tools[toolId-1]:rig?s.vr[id]:s.guns[id];
    auto& spec=profile[id];
    uint64_t now=info.hudTimeMs?info.hudTimeMs:GetTickCount64();
    s.update(info,now);
    float clock=float(now%1000000)*.001f;
    float age=std::max(0.f,info.shotAge);
    auto* action=&gun.idle;
    float frame=std::fmod(clock*action->fps,float(std::max(1u,action->frames-1)));
    if(!tool && info.reloadProgress>=0 && gun.reload.frames) {
        action=&gun.reload;
        frame=std::clamp(info.reloadProgress,0.f,1.f)*(action->frames-1);
    } else if(age<gun.fire.duration()) {
        action=&gun.fire;
        frame=age*action->fps;
    } else if(info.flat && s.drawAge<gun.draw.duration()) {
        action=&gun.draw;
        frame=s.drawAge*action->fps;
    }
    if(rig)s.pose[0]=Bone{{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};
    else sample(*action,gun.bones,frame,spec.root,info.flat,s.pose.data());
    // The PC animation parks the remote in a second, off-screen hand.
    // Its rigid triangles all use bone 44. Collapse them in VR so the
    // remote does not float beside the player's independently tracked hand.
    if(!info.flat && id==Slam) s.pose[44]={};
    ctx->UpdateSubresource(s.skin.Get(),0,nullptr,s.pose.data(),0,0);

    Transform t{};
    t.linear=srgb?1.f:0.f;
    t.blue=id==4?1.f:0.f;
    t.heat=(id<=5||id==7)&&(rig||action==&gun.fire)?std::max(0.f,1.f-age/.069f):0.f;
    t.size=id==5||id==7?.126f:.081f;
    const auto tip=rig?weaponRig(id,info.selectedId).tip:apply(s.pose[spec.root],spec.tip);
    const Track* reloadTrack=nullptr;
    auto transformPoint=[](const Transform& m,Vec p){return m.x*p.x+m.y*p.y+m.z*p.z;};
    auto animate=[&](Transform& m,const JointPose& pose,Vec pivot=Vec{}){
        Transform orig=m;
        m.x=transformPoint(orig,pose.rotate({1,0,0}));
        m.y=transformPoint(orig,pose.rotate({0,1,0}));
        m.z=transformPoint(orig,pose.rotate({0,0,1}));
        m.origin=orig.origin+transformPoint(orig,pose.delta+pivot)-transformPoint(m,pivot);
    };
    if(tool && !info.flat){
        const auto& aim=hand.aim.ok?hand.aim:hand.grip;
        // The local GMod mesh is stored as right, forward, up in metres.
        t.x=tracking::rotate(aim,{info.mainHand?1.f:-1.f,0,0});
        if(toolId==3 && info.twoHand){t.lever[0]=.5f*info.pull;t.lever[1]=1;t.lever[2]=.13f;}
        t.y=tracking::rotate(aim,{0,0,-1});
        t.z=tracking::rotate(aim,{0,1,0});
        t.origin=point(hand.grip);t.heat=0;
    }else if(tool) {
        t.flat=1.f;t.heat=0;
        t.x={1,0,0};t.y={0,0,-1};t.z={0,1,0};
        t.origin={.136f+.006f*std::sin(s.phase)*s.speed,-.079f+.004f*std::cos(s.phase*2)*s.speed,-.39f};
    } else if(mw && info.flat) {
        float reload=std::sin(3.141593f*std::clamp(info.reloadProgress,0.f,1.f));
        float recoil=std::max(0.f,1.f-age/.14f);
        float tilt=.021f*s.speed*std::sin(s.phase);
        float rise=.025f*recoil;
        t.x={std::cos(tilt),std::sin(tilt),0};
        Vec y={-std::sin(tilt),std::cos(tilt),0},z={0,0,1};
        t.y=y*std::cos(rise)+z*std::sin(rise);
        t.z=z*std::cos(rise)-y*std::sin(rise);
        t.origin={.122f+.008f*s.speed*std::sin(s.phase)-.039f*reload,
                  (id==1?-.111f:-.153f)+.005f*s.speed*std::cos(s.phase*2)+.026f*reload,
                  -.323f+.033f*recoil-.019f*reload};
        auto& clips=gun.motion;
        if(info.reloadProgress>=0){
            reloadTrack=(!info.ammo && clips[3].duration()>0)?&clips[3]:&clips[2];
            animate(t,reloadTrack->get(info.reloadProgress,0,.78f));
        }else if(age<clips[0].duration()){
            animate(t,clips[0].get(age/clips[0].duration()));
        }else if(s.drawAge<clips[4].duration()){
            float progress=s.drawAge/clips[4].duration();
            auto pose=clips[4].get(progress,0,.63f);
            pose.delta=pose.delta-clips[4].get(1,0,.63f).delta;
            animate(t,pose);
        }
        if(info.zoom && info.reloadProgress<0 && info.sprint<.2f){
            t.x={1,0,0};t.y={0,1,0};t.z={0,0,1};
            auto at=lensPosition(id,info.selectedId,info.optic);
            t.origin={-at.x,-at.y-.002f+.011f*recoil,-.256f-at.z+.025f*recoil};
        }
        t.flat=1;
    } else if(info.flat) {
        // Source (+X forward, +Y left, +Z up) to the flat eye. Match the
        // port's sway and gait without injecting that motion into OpenXR.
        const float side=std::sin(s.phase-.22f)*s.speed;
        const float bob=-.16f*std::cos(2.f*s.phase)*s.speed+.034f*std::sin(clock*1.95f);
        const float roll=side*.013f+std::clamp(s.lagX,-.12f,.12f)*.12f;
        const float c=std::cos(roll),r=std::sin(roll);
        Vec right=tracking::rotate(f.head,{1,0,0}),up=tracking::rotate(f.head,{0,1,0});
        Vec forward=tracking::rotate(f.head,{0,0,-1});
        float pitch=-s.lagY*.21f+.006f*std::max(0.f,1.f-age*6);
        t.flat=1.f;
        t.x=(forward+right*(s.lagX*.24f)+up*pitch)*.0254f;
        t.y=(right*(-c)+up*(-r))*.0254f;
        t.z=(right*(-r)+up*c)*.0254f;
        t.origin=point(f.head)+(right*(side*.25f)+up*bob)*.0254f;
    } else {
        const auto& aim=melee(id)||!hand.aim.ok?hand.grip:hand.aim;
        Vec right=tracking::rotate(aim,{1,0,0});
        Vec forward=tracking::rotate(aim,{0,0,-1});
        Vec up=tracking::rotate(aim,{0,1,0});
        if(rig){
            t.x=right*(info.mainHand?1.f:-1.f);t.y=up;t.z=forward*(-1.f);
            t.origin=point(hand.grip);
            // The HLVR hook points along +Y. Redux traces the bend towards
            // the knuckles (-Y), 52.43 cm from the palm.
            if(id==10 && info.twoHand){t.lever[0]=.5f*info.pull;t.lever[2]=.12225f;}
            if(id==2 && info.spin!=0){
                // Revolve the model around the trigger guard. Keep the palm tracked.
                float theta=info.spin;
                Vec y=t.y,z=t.z;
                t.y=y*std::cos(theta)+z*std::sin(theta);
                t.z=z*std::cos(theta)-y*std::sin(theta);
                t.origin=t.origin+(y-t.y)*.035f-(z-t.z)*.035f;
            }
            if(id==Crowbar){
                t.x=t.x*(-1.f);t.y=t.y*(-1.f);
                t.origin=t.origin+forward*.0667f;
            }
        } else {
        // Bind-space +X left, -Y barrel, +Z top. Crowbar and baton handles
        // instead run along +Z and sit inside the same fist as the katana.
        t.x=right*(-spec.scale);
        t.y=(melee(id)?up:forward*(-1.f))*spec.scale;
        t.z=(melee(id)?forward:up)*spec.scale;
        float kick=melee(id)?0.f:std::max(0.f,1.f-age*7.f)*(id==2||id==5?.019f:.010f);
        t.origin=point(hand.grip)-t.x*spec.grip.x-t.y*spec.grip.y-t.z*spec.grip.z-forward*kick;
        }
    }
    t.tip=t.origin+t.x*tip.x+t.y*tip.y+t.z*tip.z;
    // The flat animation root carries the original screen-space offset.
    // In XR use the same bind-space muzzle and controller pose as the ray.
    // Sprint the complete assembly, including animated hands, around a grip
    // pivot. Leave tracking and camera projection untouched in the headset.
    if(info.flat && mw && info.sprint>.001f){
        float run=info.sprint;
        auto& clips=gun.motion;
        animate(t,clips[5].get(run,0,.73f));
        if(clips[1].duration()>0)animate(t,clips[1].get(std::fmod(clock/clips[1].duration(),1.f),0,.68f*run));
    }else if(info.flat && info.sprint>.001f){
        float run=std::clamp(info.sprint,0.f,1.f);
        float swing=std::sin(s.phase), bounce=std::cos(s.phase*2);
        float yaw=(-.34f+.041f*swing)*run, pitch=(-.095f+.022f*bounce)*run;
        float roll=(.29f+.046f*swing)*run;
        Vec right=tracking::rotate(f.head,{1,0,0}), up=tracking::rotate(f.head,{0,1,0});
        Vec forward=tracking::rotate(f.head,{0,0,-1});
        auto rot=[](Vec v,Vec axis,float angle){
            float c=std::cos(angle);
            return v*c+tracking::cross(axis,v)*std::sin(angle)+axis*((axis.x*v.x+axis.y*v.y+axis.z*v.z)*(1.f-c));
        };
        auto turn=[&](Vec v){return rot(rot(rot(v,right,pitch),up,-yaw),forward,roll);};
        Vec pivot=point(f.head)+forward*.27f+right*.105f-up*.079f;
        t.origin=pivot+turn(t.origin-pivot)+(up*(-.017f+.007f*bounce)+right*(.012f*swing)-forward*.014f)*run;
        t.x=turn(t.x);t.y=turn(t.y);t.z=turn(t.z);
    }
    if(mw)t.tip=t.origin+t.x*tip.x+t.y*tip.y+t.z*tip.z;
    if(!rig && !info.flat && !tool && !melee(id) && hand.aim.ok)
        t.tip=point(hand.grip)+tracking::rotate(hand.aim,laserOffset(id));
    ctx->UpdateSubresource(s.transform.Get(),0,nullptr,&t,0,0);
    UINT stride=sizeof(Vertex),offset=0;
    ctx->IASetVertexBuffers(0,1,gun.vertices.GetAddressOf(),&stride,&offset);
    ctx->IASetInputLayout(s.layout.Get());
    ctx->VSSetShader(s.vs.Get(),nullptr,0);
    ctx->PSSetShader(s.ps.Get(),nullptr,0);
    ctx->VSSetConstantBuffers(1,1,s.transform.GetAddressOf());
    ctx->VSSetConstantBuffers(2,1,s.skin.GetAddressOf());
    ctx->PSSetConstantBuffers(1,1,s.transform.GetAddressOf());
    ctx->PSSetSamplers(0,1,s.filter.GetAddressOf());
    Transform magPose=t,boltPose=t;
    for(unsigned i=0;i<gun.parts.size();++i) {
        if(!rig && !info.flat && (tool ? toolId!=3 && i+1==gun.parts.size() : i==spec.arms)) continue;
        // The shotgun shell is parked below the flat camera when not loading.
        if(!rig && !info.flat && id==5 && i==0 && action!=&gun.reload) continue;
        auto& surface=gun.parts[i];
        if(mw && (surface.kind==5 || surface.kind==6)){
            if((surface.kind==5)==(info.optic!=0))continue;
            ctx->UpdateSubresource(s.transform.Get(),0,nullptr,&t,0,0);
        }else if(rig) {
            Transform p=t;
            const int phase=info.loadPhase;
            float pull=info.pull, extraction=info.extract;
            if(mw && info.flat && info.reloadProgress>=0){
                const auto& timeline=iw5::items[info.selectedId-iw5::first];
                const float v=info.reloadProgress,a=timeline.mark[0],b=timeline.mark[1],c=timeline.mark[2];
                extraction=std::clamp(std::min(v-a+.045f,b-v+.045f)*19.f,0.f,4.2f);
                pull=std::max(0.f,1.f-std::abs(v-c)*12.f);
            }
            switch(surface.kind){
            case 1: // seated magazine, rebar or rocket
                if(info.drop.id==id && info.drop.release.ok){
                    auto& drop=info.drop;
                    const float dt=drop.age,angle=dt*5.4f;
                    Transform fall=t;
                    Vec y=tracking::rotate(drop.release,{0,1,0});
                    Vec z=tracking::rotate(drop.release,{0,0,1});
                    fall.x=tracking::rotate(drop.release,{info.mainHand?1.f:-1.f,0,0});
                    fall.y=y*std::cos(angle)+z*std::sin(angle);
                    fall.z=z*std::cos(angle)-y*std::sin(angle);
                    const Vec pivot=weaponRig(id,info.selectedId).port;
                    fall.origin=point(drop.release)-y*(drop.extract+.80f*dt)+fall.x*(dt*.13f)
                        +Vec{0,-4.905f*dt*dt,0}+(y-fall.y)*pivot.y+(z-fall.z)*pivot.z;
                    ctx->UpdateSubresource(s.transform.Get(),0,nullptr,&fall,0,0);
                    ctx->PSSetShaderResources(0,1,surface.map.GetAddressOf());
                    ctx->Draw(surface.vertices,surface.first);
                }
                if(phase==1 || ((id>=6 || info.selectedId==56) && info.ammo==0))continue;
                if(reloadTrack && info.selectedId!=56){
                    auto pose=reloadTrack->get(info.reloadProgress,1);
                    animate(p,pose,weaponRig(id,info.selectedId).port);
                }else p.origin=p.origin-t.y*(extraction*.085f);
                magPose=p;
                break;
            case 2: {
                if(info.selectedId==56){
                    float open=phase==1?1.f:phase==2?1.f-pull:std::min(1.f,extraction);
                    p.origin=p.origin-t.z*(.085f*open);
                    break;
                }
                if(reloadTrack){
                    auto shift=reloadTrack->get(info.reloadProgress,2);
                    if(std::abs(shift.delta.z)>.001f){
                        animate(p,shift,weaponRig(id,info.selectedId).slide);
                        boltPose=p;break;
                    }
                }
                const float blow=std::max(0.f,1.f-std::abs(age-.027f)/.027f);
                float slide=std::max(pull,id==5?0.f:blow);
                if(id==1 && !info.ammo && phase!=2)slide=1.f;
                // Relative travel measured from the local VR pull, pump and AR2 fire clips.
                p.origin=p.origin+t.z*(slide*(id==5?.0795f:id==3?.0533f:id==4?-.1019f:.0613f));boltPose=p;
                break;
            }
            case 3: {
                const auto& off=f.hand[1-info.mainHand].grip;
                if(!info.spare || !off.ok)continue;
                p.x=tracking::rotate(off,{info.mainHand?1.f:-1.f,0,0});
                p.y=tracking::rotate(off,{0,1,0});
                p.z=tracking::rotate(off,{0,0,1});
                p.origin=point(off);
                // Keep the magazine lips and the top of a shell outside the palm.
                if(id==1 || id==3)p.origin=p.origin+p.y*.021f-p.z*.021f;
                if(id==5)p.origin=p.origin-p.y*.044f-p.z*.048f;
                if(id==2)p.origin=p.origin+p.z*.029f;
                break;
            }
            case 4:case 5:case 6: // cylinder, brass and rounds move together
                if(surface.kind>=5 && phase==1)continue;
                if(surface.kind==6 && !info.ammo)continue;
                if(phase){
                    // idle_open rotates both the hinge and cylinder about the same pivot.
                    float theta=(1.f-pull)*1.57079633f,c=std::cos(theta),sine=std::sin(theta);
                    p.x=t.x*c+t.y*sine;p.y=t.y*c-t.x*sine;
                    p.origin=t.origin+(t.x-p.x)*(-.0043f)+(t.y-p.y)*.0367f;
                }
                break;
            }
            ctx->UpdateSubresource(s.transform.Get(),0,nullptr,&p,0,0);
        }

        ctx->PSSetShaderResources(0,1,surface.map.GetAddressOf());
        ctx->Draw(surface.vertices,surface.first);
    }
    if(mw && (info.optic || info.sensor)){
        ctx->IASetVertexBuffers(0,1,s.fittings.vertices.GetAddressOf(),&stride,&offset);
        for(auto& surface:s.fittings.parts){
            int type=int(surface.kind)-6;
            if(type==5?!info.sensor:type!=info.optic)continue;
            auto at=railPosition(id,info.selectedId,type);
            auto world=t;
            world.origin=t.origin+t.x*at.x+t.y*at.y+t.z*at.z;
            ctx->UpdateSubresource(s.transform.Get(),0,nullptr,&world,0,0);
            ctx->PSSetShaderResources(0,1,surface.map.GetAddressOf());
            ctx->Draw(surface.vertices,surface.first);
        }
    }
    if(t.heat>0.f) {
        if(rig)ctx->UpdateSubresource(s.transform.Get(),0,nullptr,&t,0,0);
        ctx->IASetInputLayout(nullptr);
        ctx->VSSetShader(s.flashVS.Get(),nullptr,0);
        ctx->PSSetShader(s.flashPS.Get(),nullptr,0);
        ctx->OMSetBlendState(s.add.Get(),nullptr,~0u);
        ctx->OMSetDepthStencilState(s.readOnly.Get(),0);
        ctx->Draw(3,0);
        ctx->OMSetBlendState(nullptr,nullptr,~0u);
        ctx->OMSetDepthStencilState(nullptr,0);
    }
    if(mw && info.flat && flatHands){
        VrFrame pc=f;
        auto params=info;
        params.drawGun=true;params.twoHand=true;params.slot=1;params.mainHand=1;
        auto& held=pc.hand[1];
        held.grip=motion::basis(t.origin,t.y-t.z*.13f,t.y*.13f+t.z);
        held.trigger=age<.13f?1.f:.1f;
        const auto& rig=weaponRig(id,info.selectedId);
        auto at=[&](Vec p){return t.origin+t.x*p.x+t.y*p.y+t.z*p.z;};
        Vec support=id==1?t.origin-t.x*.044f-t.z*.033f-t.y*.021f:at(rig.front);
        // Tilt the support wrist down toward the lower screen edge.
        // Keep reload targets in the animated magazine and bolt spaces.
        Vec palm=t.y,back=t.z*.68f-t.x*.74f;
        if(id!=1){
            support=support-t.y*.021f-t.x*.008f;
            palm=t.y*.66f+t.z*.61f-t.x*.44f;
            back=t.z*.58f-t.x*.42f-t.y*.82f;
        }
        float v=info.reloadProgress;
        if(v>=0){
            auto& timing=iw5::items[info.selectedId-iw5::first];
            float a=timing.mark[0],b=timing.mark[1],c=timing.mark[2];
            float pull=std::max(0.f,1.f-std::abs(v-c)*12.f);
            Vec port=magPose.origin+transformPoint(magPose,rig.port)-magPose.y*.036f;
            Vec slide=boltPose.origin+transformPoint(boltPose,rig.slide)-t.x*.022f;
            float load=std::clamp(std::min(v/.12f,(1-v)/.11f),0.f,1.f);
            float close=std::clamp((v-b)/std::max(.015f,c-b),0.f,1.f);
            support=support*(1-load)+(port*(1-close)+slide*close)*load;
            params.spare=v<c;params.pull=pull;
        }
        pc.hand[0].grip=motion::basis(support,palm,back);
        flatHands->draw(ctx,pc,1,params,srgb);
        flatHands->draw(ctx,pc,0,params,srgb);
    }
}

