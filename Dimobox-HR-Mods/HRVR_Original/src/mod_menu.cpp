// Dimobox Mods. Composited before eye capture; no ImGui or native game patch.
#include "mod_menu.hpp"
#include <reshade_api.hpp>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <xinput.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern void vrLog(const char*,...);

namespace {
using Microsoft::WRL::ComPtr;
struct Area {
    float x,y,w,h;
    bool contains(float u,float v) const {return u>=x && u<x+w && v>=y && v<y+h;}
};
// The launcher buttons share their visual bounds with mouse and Touch picking.
// Keep the pair centred on the old column in the 1600 x 900 safe area.
constexpr float entryScale=.85f;
constexpr float entryWidth=300*entryScale,entryHeight=67*entryScale;
constexpr Area entries[]={{1240-entryWidth/2,754-entryHeight,entryWidth,entryHeight},
                          {1240-entryWidth/2,765,entryWidth,entryHeight}};
constexpr Area engines[]={{378,274,413,63},{809,274,413,63}};
constexpr Area mapCards[]={{378,352,413,226},{809,352,413,226}};
constexpr Area smallMap(int i){return {378.f+(i%2)*431,352.f+(i/2)*118,413,108};}
constexpr int firstImport=8;
constexpr Area configureMaps{378,587,844,54};
constexpr Area buttons[]={{378,285,844,116},{378,413,844,116},
                          {378,547,413,88},{809,547,413,88},{1155,174,66,64}};
constexpr int closeId=4,tabId=5,prevPage=6,nextPage=7;
constexpr Area tabs[]={{615,178,183,63},{814,178,186,63}};
constexpr Area pages[]={{378,569,80,65},{1142,569,80,65}};
constexpr Area scriptRow(int i){return {378,277.f+72*i,844,63};}
constexpr size_t pageSize=4;
Area checkbox(Area row) {return {row.x+735,row.y+(row.h-36.f)/2,76,36};}
int scriptCount(const ModOptions& o,size_t page) {
    return int(std::min(pageSize,o.scripts.size()-page*pageSize));
}
constexpr unsigned up=1,down=2,confirm=4,back=8,shortcut=16,click=32,mapsKey=64,
                   previous=128,following=256,categoryKey=512;
struct Canvas {
    float w=1600,h=900,left=0,top=0;
    void size(float width,float height) {
        const float k=std::min(width/1600,height/900);
        w=width/k;h=height/k;
        left=(w-1600)*.5f;top=(h-900)*.5f;
    }
    int entry(float u,float v) const {
        for(int i=0;i<2;++i) if(entries[i].contains(u*w-left,v*h-top)) return i;
        return -1;
    }
};
struct Glyph {int x,y,w,h,dx,dy,advance;};
struct Font {
    std::array<Glyph,0x500> chars{};
    ComPtr<ID3D11ShaderResourceView> view;
    int w=0,h=0;
    static std::vector<uint8_t> read(const std::string& path) {
        std::vector<uint8_t> data;
        if(auto f=std::fopen(path.c_str(),"rb")) {
            std::fseek(f,0,SEEK_END);
            const long n=std::ftell(f);
            if(n>0 && n<=4194310) {
                std::rewind(f);
                data.resize(size_t(n));
                if(std::fread(data.data(),1,n,f)!=size_t(n)) data.clear();
            }
            std::fclose(f);
        }
        return data;
    }
    bool load(ID3D11Device* device,const std::string& dir) {
        const auto font=read(dir+"hr_menu.fnt"),pixels=read(dir+"hr_menu_0.a8");
        if(font.size()<4 || std::memcmp(font.data(),"BMF\3",4) ||
           pixels.size()<6 || std::memcmp(pixels.data(),"A8",2)) return false;
        auto u16=[](const uint8_t* d){return d[0]+(int(d[1])<<8);};
        auto u32=[&](const uint8_t* d){return unsigned(u16(d))+(unsigned(u16(d+2))<<16);};
        w=u16(&pixels[2]);h=u16(&pixels[4]);
        if(w<=0 || h<=0 || w>2048 || h>2048 || pixels.size()!=size_t(w*h+6)) return false;
        chars.fill({});
        for(size_t i=4;i+5<=font.size();) {
            const unsigned type=font[i],size=u32(&font[i+1]);i+=5;
            if(size>font.size()-i) return false;
            if(type==4) for(size_t j=0;j+20<=size;j+=20) {
                const auto* g=&font[i+j];
                const auto key=u32(g);
                if(key>=chars.size() || g[18]) continue;
                Glyph glyph{u16(g+4),u16(g+6),u16(g+8),u16(g+10),
                            int16_t(u16(g+12)),int16_t(u16(g+14)),int16_t(u16(g+16))};
                if(glyph.x+glyph.w<=w && glyph.y+glyph.h<=h) chars[key]=glyph;
            }
            i+=size;
        }
        if(!chars[L'М'].advance || !chars[L'M'].advance) return false;
        D3D11_TEXTURE2D_DESC d{};
        d.Width=w;d.Height=h;d.MipLevels=0;d.ArraySize=1;d.Format=DXGI_FORMAT_R8_UNORM;
        d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        d.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        ComPtr<ID3D11Texture2D> texture;
        if(FAILED(device->CreateTexture2D(&d,nullptr,&texture)) ||
           FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&view))) return false;
        ComPtr<ID3D11DeviceContext> ctx;
        device->GetImmediateContext(&ctx);
        ctx->UpdateSubresource(texture.Get(),0,nullptr,pixels.data()+6,w,0);
        ctx->GenerateMips(view.Get());
        return true;
    }
};
constexpr char shader[]=R"hlsl(
struct Out {float4 pos:SV_Position; float2 uv:TEXCOORD; float4 col:COLOR;};
Out vs(float2 pos:POSITION,float2 uv:TEXCOORD,float4 col:COLOR){
    Out o;o.pos=float4(pos,0,1);o.uv=uv;o.col=col;return o;
}
Texture2D<float> atlas:register(t0);
SamplerState linearClamp:register(s0);
float4 ps(Out i):SV_Target {
    float alpha=i.uv.x<0 ? 1 : atlas.Sample(linearClamp,i.uv);
    return float4(i.col.rgb,i.col.a*alpha);
}
)hlsl";
struct Vertex {float x,y,u,v;uint32_t color;};
// Input is 0xRRGGBB, output is DXGI R8G8B8A8 in display space.
constexpr uint32_t color(unsigned rgb,unsigned a=255) {
    return ((rgb&255)<<16) | (rgb&0xff00) | ((rgb>>16)&255) | ((a&255)<<24);
}
constexpr auto white=color(0xf1fbff),blue=color(0x74e5ff),soft=color(0x94b8ca),
    border=color(0x376072),orange=color(0xffaf54),dim=color(0x688190),ink=color(0x071723);
constexpr UINT capacity=9216;

struct Painter {
    const Font& font;
    const Canvas& space;
    Vertex* vertices;
    UINT n=0;
    void vertex(float x,float y,uint32_t c,float u=-1.f,float v=-1.f) {
        if(n<capacity) vertices[n++]={(x+space.left)*2/space.w-1,1-(y+space.top)*2/space.h,u,v,c};
    }
    void box(float x,float y,float w,float h,uint32_t c) {
        vertex(x,y,c);vertex(x+w,y,c);vertex(x,y+h,c);
        vertex(x+w,y,c);vertex(x+w,y+h,c);vertex(x,y+h,c);
    }
    void outline(Area a,float t,uint32_t c) {
        box(a.x,a.y,a.w,t,c);box(a.x,a.y+a.h-t,a.w,t,c);
        box(a.x,a.y+t,t,a.h-2*t,c);box(a.x+a.w-t,a.y+t,t,a.h-2*t,c);
    }
    void line(float x,float y,float x1,float y1,float t,uint32_t c) {
        const float dx=x1-x,dy=y1-y,k=t*.5f/std::sqrt(dx*dx+dy*dy);
        const float u=dy*k,v=-dx*k;
        vertex(x-u,y-v,c);vertex(x+u,y+v,c);vertex(x1-u,y1-v,c);
        vertex(x+u,y+v,c);vertex(x1+u,y1+v,c);vertex(x1-u,y1-v,c);
    }
    void text(const wchar_t* name,float x,float mid,float height,uint32_t c,
              float align=0,float maxWidth=1600) {
        float total=0;
        for(auto p=name;*p;++p) if(*p<font.chars.size()) total+=font.chars[*p].advance+1;
        const float k=std::min(height/53.f,maxWidth/std::max(1.f,total));
        x-=total*k*align;
        for(auto p=name;*p;++p) {
            if(*p>=font.chars.size()) continue;
            const auto& g=font.chars[*p];
            if(g.w && g.h) {
                float px=x+k*g.dx,py=mid+k*(g.dy-53.5f);
                for(int i:{0,1,2,1,3,2}) {
                    float dx=(i&1)?float(g.w):0,dy=(i&2)?float(g.h):0;
                    vertex(px+k*dx,py+k*dy,c,(g.x+dx)/font.w,(g.y+dy)/font.h);
                }
            }
            x+=k*(g.advance+1);
        }
    }
    void stack(float x,float y,uint32_t c,float k=1) {
        for(int i=0;i<3;++i) {
            float t=y+float(i)*9*k;
            line(x-19*k,t-8*k,x,t,3*k,c);line(x,t,x+19*k,t-8*k,3*k,c);
        }
        line(x-19*k,y-8*k,x,y-16*k,3*k,c);line(x,y-16*k,x+19*k,y-8*k,3*k,c);
    }
    void foldedMap(float x,float y,uint32_t c,float k=1) {
        for(int i=0;i<4;++i) {
            const float a=x+(-21+i*14)*k,b=y+(i%2?-4:4)*k;
            line(a,b-14*k,a,b+14*k,3*k,c);
            if(i==3) break;
            for(int j:{-14,14}) line(a,b+j*k,a+14*k,b+(j+(i%2?8:-8))*k,3*k,c);
        }
    }
    void launch(bool hover,bool en,bool vr,bool maps) {
        const auto a=entries[maps];
        constexpr float k=entryScale;
        const float mid=a.y+a.h*.5f;
        const auto accent=hover?orange:blue;
        box(a.x,a.y,a.w,a.h,hover?color(0x0d465e,245):color(0x061d2a,240));
        outline(a,2*k,hover?white:blue);
        box(a.x,a.y,6*k,a.h,accent);
        if(maps) foldedMap(a.x+43*k,mid,accent,k);
        else stack(a.x+43*k,mid,accent,k);
        text(maps?(en?L"MAPS":L"КАРТЫ"):(en?L"MODS":L"МОДЫ"),a.x+143*k,mid-k,31*k,hover?white:blue,.5f);
        const Area key{a.x+226*k,a.y+14*k,53*k,39*k};
        outline(key,1.6f*k,hover?white:soft);
        text(maps?(vr?L"RT":L"F4"):(vr?L"X":L"F3"),key.x+key.w*.5f,mid,20*k,hover?white:soft,.5f);
    }
    void toggle(int i,bool picked,bool enabled,bool available,const wchar_t* heading,
                const wchar_t* description,bool en) {
        const auto& a=buttons[i];
        const auto tint=available?(enabled?blue:soft):dim;
        box(a.x,a.y,a.w,a.h,picked?color(0x153648):color(0x0d2533));
        if(picked) {outline(a,2,blue);box(a.x,a.y,6,a.h,blue);}
        text(i?L"02":L"01",a.x+51,a.y+55,28,picked?orange:tint,.5f);
        box(a.x+91,a.y+23,2,70,picked?color(0x3e7081):border);
        text(heading,a.x+119,a.y+37,28,white,0,496);
        text(description,a.x+119,a.y+80,19,available?soft:orange,0,521);
        if(available) switcher(a,enabled,en);
        else text(en?L"MISSING":L"НЕТ ФАЙЛОВ",a.x+809,a.y+56,18,orange,1);
    }
    void panel(const ModOptions& o,int choice,bool vr,bool pad,bool scripts,size_t page,bool maps,bool redux) {
        const bool en=o.english;
        box(-space.left,-space.top,space.w,space.h,color(0x010b13,180));
        const Area b{345,152,910,596};
        box(b.x,b.y,b.w,b.h,color(0x061620,252));outline(b,1.5f,border);
        box(b.x,b.y,b.w,5,blue);
        if(maps) foldedMap(405,208,blue);else stack(405,208,blue);
        text(maps?(en?L"MAPS":L"КАРТЫ"):(en?L"MODS":L"МОДЫ"),451,208,38,white);
        text(vr?L"VR":en?L"PC":L"ПК",1093,208,25,blue,.5f);
        box(1134,190,2,36,border);
        if(choice==closeId) box(1155,174,66,64,color(0x214054));
        line(1177,196,1199,218,3,choice==closeId?white:orange);
        line(1177,218,1199,196,3,choice==closeId?white:orange);
        box(378,257,844,1.5f,border);
        if(!maps && !o.scripts.empty()) {
            for(int i=0;i<2;++i) {
                bool active=i==int(scripts);
                bool focus=!active && choice==tabId;
                const auto t=tabs[i];
                auto accent=focus?orange:active?blue:soft;
                if(active||focus) box(t.x,t.y,t.w,t.h,focus?color(0x1b4051):color(0x0d2937));
                if(active||focus) box(t.x,t.y+t.h-3,t.w,3,accent);
                text(i?(en?L"SCRIPTS":L"СКРИПТЫ"):(en?L"MODS":L"МОДУЛИ"),t.x+t.w*.5f,t.y+29,20,accent,.5f);
            }
        }
        if(maps) mapList(o,choice,redux,vr);
        else if(scripts) scriptList(o,choice,page);
        else modules(o,choice,vr);
        box(378,662,844,1.5f,border);
        const wchar_t* keys=vr?(en?L"Stick   /   A   Select     B   Back":L"Стик   /   A   Выбрать     B   Назад"):
            pad?(en?L"D-pad   /   X   Select     Y   Back":L"Крестовина   /   X   Выбрать     Y   Назад"):
            (en?L"Enter   Select     Esc   Back":L"Enter   Выбрать     Esc   Назад");
        text(keys,379,703,19,soft,0,486);
        int count=int(o.hl2&&o.assetsHL2)+int(o.sandbox);
        if(maps) {
            text(redux?L"hr.x64.exe":L"Dimobox-Sandbox.exe",1221,703,19,redux?orange:blue,1);
        } else if(scripts) {
            text(en?L"Applied on restart":L"Вступят в силу после перезапуска",1221,703,19,orange,1,345);
        } else {
            auto active=std::wstring(en?L"ENABLED    ":L"ВКЛЮЧЕНО    ")+std::to_wstring(count)+L" / 2";
            text(active.c_str(),1221,703,19,blue,1);
        }
    }
    void engineButton(const ModOptions& o,int i,Area a,bool hover,bool active,bool tab) {
        const bool en=o.english,enabled=(i || o.assetsMaps || o.range) && (tab || o.sandbox);
        auto c=enabled?(hover?white:i?orange:blue):dim;
        const wchar_t* state=i?(en?L"Experimental":L"Экспериментально"):
            (o.assetsMaps?(en?L"Stable":L"Стабильно"):(en?L"Files missing":L"Нет файлов"));
        box(a.x,a.y,a.w,a.h,hover?color(0x194358):active?color(0x153648):color(0x0b202e));
        outline(a,hover?2.f:1.f,hover?white:active?c:border);
        if(active) box(a.x,a.y+a.h-4,a.w,4,c);
        const float y=a.y+a.h*.5f;
        text(i?L"Redux":L"Dimobox",a.x+20,y-1,26,c,0,145);
        text(state,a.x+375,y,18,enabled?(i?orange:blue):dim,1,190);
        if(!tab) {
            line(a.x+387,y-7,a.x+394,y,2,c);
            line(a.x+394,y,a.x+387,y+7,2,c);
        }
    }
    void mapList(const ModOptions& o,int choice,bool redux,bool vr) {
        const bool en=o.english,enabled=(redux || o.assetsMaps) && o.sandbox;
        const bool imported=redux && o.reduxMaps;
        for(int i=0;i<2;++i) {
            engineButton(o,i,engines[i],choice==i,redux==bool(i),true);
            if(imported) continue;
            const Area a=mapCards[i];
            const bool focus=enabled && choice==i+2;
            const auto c=enabled?(focus?white:redux?orange:blue):dim;
            box(a.x,a.y,a.w,a.h,focus?color(0x153648):color(0x0d2533));
            const float x=a.x+a.w*.5f,y=a.y+91;
            box(a.x,a.y,a.w,136,color(0x061c29));
            // Schematic thumbnails without dependencies on the map archives.
            box(a.x,y,a.w,2,border);
            for(int k=-4;k<=4;++k) line(x+24*k,y,x+51*k,y+43,1.3f,border);
            for(int k:{8,19,35}) box(a.x,y+k,a.w,1,border);
            if(redux && !i) {
                for(int k=0;k<48;++k) {
                    constexpr float step=6.2831853f/48;
                    line(x+124*std::cos(k*step),y-13+42*std::sin(k*step),
                         x+124*std::cos((k+1)*step),y-13+42*std::sin((k+1)*step),2,c);
                }
                for(int side:{-1,1}) {
                    box(x+side*35-4,y-32,8,38,c);
                    box(x+side*162-6,y-38,12,5,c);
                    box(x+side*162-1,y-33,2,34,c);
                }
                box(x-35,y-15,70,4,c);
            } else if(redux) {
                for(int k=0;k<4;++k) {
                    float w=136.f-26*k,top=y-73.f+14*k,bottom=y+31.f-8*k;
                    for(int side:{-1,1}) {
                        line(x+side*w,bottom,x+side*w,top+14,2,c);
                        line(x+side*w,top+14,x+side*(w-20),top,2,c);
                    }
                    box(x-w+20,top,2*w-40,2,c);
                }
            } else if(i==0) {
                for(int b=0;b<3;++b) {
                    const float w=58,h=b==1?84.f:b==0?47.f:62.f;
                    const float p=x-95+66*b;
                    box(p,y-h,w,h,ink);outline({p,y-h,w,h},2,c);
                    for(int j=0;j<3;++j) for(int r=0;r<int((h-12)/14);++r)
                        box(p+9+j*14,y-h+10+r*14,10,7,c);
                }
            } else {
                line(x-121,y,x,y-37,2,c);line(x,y-37,x+121,y,2,c);
                line(x-121,y,x,y+34,2,c);line(x,y+34,x+121,y,2,c);
                for(int k=1;k<=4;++k) {
                    line(x-121+24*k,y-7*k,x+24*k,y+34-7*k,1.4f,c);
                    line(x+121-24*k,y-7*k,x-24*k,y+34-7*k,1.4f,c);
                }
            }
            text(redux?(i?L"Hall":L"Pad"):(i?L"gm_flatgrass":L"gm_construct"),
                 a.x+24,a.y+163,27,enabled?white:dim);
            text(redux?(i?L"dlc0_hall_surv":L"dlc0_pad_surv"):
                 (i?(en?L"Open field":L"Открытое поле"):(en?L"Building site":L"Стройплощадка")),
                 a.x+24,a.y+200,19,enabled?soft:dim);
            if(enabled) {
                line(x+140,y+88,x+168,y+88,3,c);
                line(x+155,y+75,x+168,y+88,3,c);line(x+168,y+88,x+155,y+101,3,c);
            } else {
                outline({x+146,y+75,16,19},2,dim);box(x+142,y+84,24,17,dim);
            }
            outline(a,focus?3.f:1.f,focus?orange:border);
        }
        if(imported) {
            constexpr const wchar_t* names[]={L"Pad",L"Hall",L"gm_construct",L"gm_flatgrass"};
            const wchar_t* desc[]={L"dlc0_pad_surv",L"dlc0_hall_surv",
                en?L"Imported map":L"Импортированная карта",en?L"Imported map":L"Импортированная карта"};
            for(int i=0;i<4;++i) {
                auto a=smallMap(i);
                bool focus=enabled && choice==(i<2?i+2:firstImport+i-2);
                auto c=!enabled?dim:focus?white:i<2?orange:blue;
                box(a.x,a.y,a.w,a.h,focus?color(0x153648):color(0x0d2533));
                box(a.x+2,a.y+2,91,a.h-4,color(0x061c29));
                float x=a.x+47,y=a.y+54;
                if(i==0) {
                    for(int side:{-1,1})box(x+side*15-2,y-19,4,38,c);
                    box(x-15,y-2,30,4,c);
                } else if(i==1) {
                    for(int step=0;step<3;++step) {
                        float w=24.f-6*step;
                        for(int side:{-1,1})line(x+side*w,y+w,x+side*w,y-w,2,c);
                        box(x-w,y-w,2*w,2,c);
                    }
                } else if(i==2) {
                    box(x-26,y+16,52,2,c);
                    for(int j=0;j<3;++j) {
                        float h=j==1?39.f:26.f;
                        outline({x-22+j*16,y+16-h,12,h},2,c);
                    }
                } else {
                    for(int side:{-1,1}) {
                        line(x+side*29,y,x,y-18,2,c);
                        line(x+side*29,y,x,y+18,2,c);
                    }
                    line(x-14,y-9,x+14,y+9,1.5f,c);line(x-14,y+9,x+14,y-9,1.5f,c);
                }
                text(names[i],a.x+113,y-20,25,enabled?white:dim,0,259);
                text(desc[i],a.x+113,y+19,17,enabled?soft:dim,0,264);
                if(enabled) {
                    line(a.x+382,y-9,a.x+391,y,2,c);
                    line(a.x+391,y,a.x+382,y+9,2,c);
                }
                outline(a,focus?3.f:1.f,focus?orange:border);
            }
        }
        if(enabled && redux) {
            const wchar_t* hint=vr?(en?L"Redux arenas     L3 or hold X   Spawn menu":L"Арены Redux     L3 или зажми X   Меню спавна"):
                (en?L"Redux arenas     F4   Spawn menu":L"Арены Redux     F4   Меню спавна");
            text(hint,800,614,22,orange,.5f,827);
        } else if(!redux && o.range && o.sandbox) {
            box(configureMaps.x,configureMaps.y,configureMaps.w,configureMaps.h,color(0x103044));
            outline(configureMaps,choice==10?3.f:1.f,choice==10?orange:blue);
            text(en?L"Tideworks    /    Training range":L"Полигон    /    Tideworks",800,614,23,white,.5f);
        } else if(enabled) {
            text(en?L"Choose a map to launch in Dimobox Engine":L"Выбери карту для запуска в Dimobox Engine",
                 800,614,22,blue,.5f);
        } else if(!o.sandbox) {
            if(choice==tabId) outline(configureMaps,2,blue);
            text(en?L"Open Mods to enable Sandbox":L"Открой «Моды», чтобы включить «Песочницу»",
                 800,614,22,choice==tabId?white:blue,.5f);
        } else text(en?L"Map files not found":L"Не найдены файлы карт",800,614,22,orange,.5f);
    }
    void scriptList(const ModOptions& o,int choice,size_t page) {
        int count=scriptCount(o,page);
        for(int i=0;i<count;++i) {
            auto row=scriptRow(i);
            size_t index=page*pageSize+i;
            const auto& mod=o.scripts[index];
            bool picked=choice==i;
            box(row.x,row.y,row.w,row.h,picked?color(0x153648):color(0x0d2533));
            if(picked){outline(row,2,blue);box(row.x,row.y,6,row.h,blue);}
            auto num=std::to_wstring(index+1);
            text(num.c_str(),row.x+46,row.y+30,20,picked?orange:soft,.5f,60);
            box(row.x+87,row.y+12,1,39,border);
            auto caption=mod.first.size()<=45?mod.first:mod.first.substr(0,39)+L"...";
            for(auto& c:caption) if(c>=font.chars.size() || font.chars[c].advance<=0) c=L'?';
            text(caption.c_str(),row.x+115,row.y+29,22,white,0,510);
            switcher(row,mod.second,o.english);
        }
        size_t last=(o.scripts.size()-1)/pageSize;
        if(!last) return;
        for(int i=0;i<2;++i) {
            const auto a=pages[i];
            bool enabled=i?page<last:page>0,picked=choice==prevPage+i && enabled;
            auto col=enabled?(picked?white:blue):dim;
            if(picked) box(a.x,a.y,a.w,a.h,color(0x153648));
            outline(a,1.5f,picked?blue:border);
            float x=a.x+a.w*.5f,dx=i?6.f:-6.f;
            line(x-dx,a.y+20,x+dx,a.y+32,3,col);
            line(x+dx,a.y+32,x-dx,a.y+44,3,col);
        }
        auto number=std::to_wstring(page+1)+L" / "+std::to_wstring(last+1);
        text(number.c_str(),800,601,21,blue,.5f);
    }
    void switcher(Area row,bool enabled,bool en) {
        const auto t=checkbox(row);
        const auto tint=enabled?blue:soft;
        text(enabled?(en?L"ON":L"ВКЛ"):(en?L"OFF":L"ВЫКЛ"),t.x-17,t.y+17,19,tint,1);
        outline(t,2,tint);
        box(t.x+(enabled?39:5),t.y+5,32,26,tint);
    }
    void modules(const ModOptions& o,int choice,bool vr) {
        const bool en=o.english;
        const wchar_t* arsenal=vr?(en?L"Hold Y + right stick   /   X   Reload":L"Удерживай Y + правый стик   /   X   Перезарядка"):
                                (en?L"3-0   -   =   [   ]   \\   /   R   Reload":L"3-0   -   =   [   ]   \\   /   R   Перезарядка");
        toggle(0,choice==0,o.hl2,o.assetsHL2,en?L"Half-Life 2 weapons":L"Оружие Half-Life 2",
            o.assetsHL2?arsenal:(en?L"Weapon files not found":L"Не найдены файлы оружия"),en);
        toggle(1,choice==1,o.sandbox,true,en?L"Sandbox":L"Песочница",o.assetsMaps?
            (en?L"Choose an engine below to see maps":L"Выбери движок ниже, чтобы открыть карты"):
            (en?L"Redux arenas available without GMod":L"Арены Redux доступны без GMod"),en);
        for(int i=0;i<2;++i) {
            engineButton(o,i,buttons[2+i],choice==i+2,false,false);
        }
    }
    void pointer(float x,float y) {
        for(int k=0;k<2;++k) {
            auto c=k?white:ink;
            float size=k?3:6;
            line(x,y,x+1,y+22,size,c);line(x,y,x+17,y+14,size,c);
            line(x+1,y+22,x+7,y+15,size,c);line(x+7,y+15,x+17,y+14,size,c);
        }
    }
};

// UI indices are deliberately independent of the protocol. A filtered page
// stores original catalog indices so search and sorting cannot change a spawn ID.
struct SpawnBrowser {
    static constexpr int pageSize=14,numTools=9,maxSections=12;
    static constexpr int sectionStart=20,prior=32,next=33,clear=34,exit=35;
    static_assert(sectionStart+maxSections<=prior);
    static constexpr Area closeBox{1293,101,60,61},searchBox{605,106,661,54};
    static constexpr Area paging[]={{555,657,85,49},{1269,657,84,49}};
    static Area category(int row){return {247,198.f+row*42,290,40};}
    static Area item(int i,bool tools) {
        if(tools) return {555,198.f+i*57,798,53};
        return {555.f+(i%2)*404,198.f+(i/2)*63,394,58};
    }
    static std::string cleaned(std::string value) {
        for(auto& c:value) {
            if(c>='A'&&c<='Z') c+='a'-'A';
            if(c=='_'||c=='-'||c=='.') c=' ';
        }
        return value;
    }
    static std::wstring wide(const std::string& value) {
        if(value.empty())return {};
        const int n=MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),nullptr,0);
        std::wstring out(n,L' ');
        MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),out.data(),n);
        return out;
    }
    static const wchar_t* toolName(int i,bool en) {
        static constexpr const wchar_t* names[][2]={
            {L"Физган    /    Взять или отпустить",L"Physgun    /    Pick up or release"},
            {L"Удалить созданный объект под прицелом",L"Remove spawned object under crosshair"},
            {L"Удалить все созданные объекты",L"Remove all spawned objects"},
            {L"Включить или выключить бессмертие",L"Toggle invulnerability"},
            {L"Бросить удерживаемый объект",L"Throw held object"},
            {L"Удалить последний созданный объект",L"Undo last spawn"},
            {L"Восстановить здоровье и боезапас",L"Restore health and ammo"},
            {L"Ноклип    /    Полёт сквозь стены",L"Noclip    /    Fly through walls"},
            {L"Нотаргет    /    Враги игнорируют игрока",L"Notarget    /    Enemies ignore player"},
            {L"Сесть в летающее такси",L"Drive hover taxi"},
            {L"Сесть в полицейскую машину",L"Drive police car"},
            {L"Сесть в спорткар",L"Drive sports car"},
            {L"Сменить вид от первого или третьего лица",L"Toggle first and third person"},
            {L"Выйти из машины",L"Leave vehicle"}
        };
        return names[i][en];
    }
    struct Section {std::string key;int count;};
    struct Entry {int section;std::string search;std::wstring title;};
    std::vector<Section> sections;
    std::vector<Entry> entries;
    std::vector<int> matches;
    const void* source=nullptr;
    int group=0,page=0,focus=0,result=0,reason=0;
    int keyFocus=-1;
    static constexpr char keys[]="1234567890QWERTYUIOPASDFGHJKL<ZXCVBNM _+";
    static Area keyBox(int i){return {247.f+(i%10)*111,267.f+(i/10)*95,105,87};}
    ULONGLONG noticeUntil=0;
    std::string query;
    bool tools() const {return group==1||group==2;}
    int pages() const {return tools()?1:std::max(1,(int(matches.size())+pageSize-1)/pageSize);}
    int visible() const {return tools()?(group==2?5:numTools):std::min(pageSize,int(matches.size())-page*pageSize);}
    std::wstring label(int i,bool en) const {
        if(i==0)return en?L"All":L"Все";
        if(i==1)return en?L"Tools":L"Инструменты";
        if(i==2)return en?L"Vehicles":L"Транспорт";
        const auto& key=sections[i].key;
        if(key=="Cut")return en?L"Cut content":L"Вырезанное";
        if(!en) {
            if(key=="Enemies")return L"Враги";
            if(key=="Props")return L"Объекты";
            if(key=="DLC props")return L"Объекты DLC";
            if(key=="Pickups")return L"Бонусы";
            if(key=="Items")return L"Предметы";
            if(key=="Models")return L"Модели";
            if(key=="Lights")return L"Освещение";
            if(key=="Other")return L"Прочее";
        }
        return wide(key);
    }
    static std::wstring cutName(const std::wstring& key,bool en) {
        if(key==L"gorilla_melee_test")return en?L"Gorilla / 30,000 HP":L"Горилла / 30 000 ОЗ";
        if(key==L"chick_test_01_a")return en?L"Chick / test prop":L"Chick / тестовый объект";
        if(key==L"kazaam_test_01_a")return en?L"Kazaam / test prop":L"Kazaam / тестовый объект";
        static constexpr struct { const wchar_t *prefix,*ru,*english; } names[]={
            {L"gorilla_melee_color_",L"Горилла / окраска ",L"Gorilla / paint "},
            {L"zombie_fast_",L"Быстрый зомби ",L"Fast zombie "},
            {L"zombie_spitter_",L"Зомби-плевальщик ",L"Spitter zombie "},
            {L"zombie_suicider_",L"Зомби-подрывник ",L"Explosive zombie "},
            {L"zombie_",L"Зомби ",L"Zombie "}
        };
        for(auto& n:names)if(key.rfind(n.prefix,0)==0)
            return (en?n.english:n.ru)+key.substr(wcslen(n.prefix));
        return key;
    }
    void filter() {
        matches.clear();
        for(int i=0;i<int(entries.size());++i) {
            const auto& e=entries[i];
            if(e.section>=0 && (group==0||group==e.section) && e.search.find(query)!=std::string::npos) matches.push_back(i);
        }
        page=focus=0;
    }
    void sync(const ModOptions& o) {
        if(!sections.empty() && source==o.catalog.data() && entries.size()==o.catalog.size())return;
        source=o.catalog.data();
        entries.clear();
        sections={{"",0},{"",numTools},{"",5}};
        for(auto& pair:o.catalog) {
            // Preserve the wire index for every subsequent entry, including
            // after a search. Never expose a rejected slot as a menu item.
            if(pair.first=="Unavailable") {entries.push_back({-1,{},{}});continue;}
            ++sections[0].count;
            int g=3;
            while(g<int(sections.size()) && sections[g].key!=pair.first)++g;
            if(g==maxSections) {g=maxSections-1;sections[g].key="Other";}
            else if(g==int(sections.size())) sections.push_back({pair.first,0});
            ++sections[g].count;
            entries.push_back({g,cleaned(pair.second),wide(pair.second)});
        }
        group=sections[0].count?0:1;query.clear();filter();
    }
    void changeGroup(int nextGroup) {
        group=nextGroup;
        if(tools())query.clear();
        filter();
    }
    void type(unsigned vk) {
        if(vk==VK_BACK) {
            if(query.empty())return;
            query.pop_back();
        } else if(vk==VK_DELETE) query.clear();
        else {
            if(query.size()>=48)return;
            char token=0;
            if(vk>='A' && vk<='Z') token=char(vk+'a'-'A');
            else if(vk>='0' && vk<='9') token=char(vk);
            else if(vk==VK_SPACE || vk==VK_OEM_MINUS || vk==VK_OEM_PERIOD)token=' ';
            if(!token || (token==' ' && (query.empty()||query.back()==' ')))return;
            query+=token;
        }
        if(tools())group=0;
        filter();
    }
    // Returns true when the overlay should be dismissed.
    bool act(ModOptions& o,unsigned pressed,unsigned textKey,float x,float y,bool moved) {
        sync(o);
        if(keyFocus>=0) {
            if((pressed&back)||((pressed&click)&&closeBox.contains(x,y))) {
                keyFocus=-1;focus=0;return false;
            }
            int hit=-1;
            for(int i=0;i<40;++i)if(keyBox(i).contains(x,y))hit=i;
            if(hit>=0&&moved&&!pressed)keyFocus=hit;
            if(pressed&(up|down))keyFocus=(keyFocus+(pressed&up?30:10))%40;
            if(pressed&(previous|following))keyFocus=keyFocus/10*10+(keyFocus+(pressed&previous?9:1))%10;
            int key=pressed&click?hit:pressed&confirm?keyFocus:-1;
            if(key==39) {keyFocus=-1;focus=0;}
            else if(key>=0) {keyFocus=key;type(key==29?VK_BACK:key==38?VK_DELETE:keys[key]);}
            else if(textKey)type(textKey);
            return false;
        }
        if(pressed&categoryKey) changeGroup((group+1)%int(sections.size()));
        if(textKey) type(textKey);
        for(int bit:{previous,following}) if(pressed&bit) {
            page=std::clamp(page+(bit==previous?-1:1),0,pages()-1);
            focus=0;
        }
        int order[pageSize+maxSections+4],total=0,hover=-1;
        auto add=[&](int id,Area a) {
            order[total++]=id;
            if(a.contains(x,y))hover=id;
        };
        for(int i=0;i<int(sections.size());++i) add(sectionStart+i,category(i));
        for(int i=0;i<visible();++i) add(i,item(i,tools()));
        if(page>0)add(prior,paging[0]);
        if(page+1<pages())add(next,paging[1]);
        add(clear,searchBox);
        add(exit,closeBox);
        // Keep focus on the intended element while aiming or paging via stick.
        if(hover>=0 && moved && !pressed && !textKey)focus=hover;
        int idx=int(std::find(order,order+total,focus)-order);
        if(idx==total) idx=group;
        if(pressed&(up|down))idx=(idx+(pressed&up?total-1:1))%total;
        focus=order[idx];
        int action=pressed&click?hover:pressed&confirm?focus:-1;
        if(action==exit)return true;
        if(action==prior||action==next) {page+=action==prior?-1:1;focus=0;}
        else if(action==clear) {if(tools())changeGroup(0);keyFocus=0;}
        else if(action>=sectionStart && action<sectionStart+int(sections.size())) changeGroup(action-sectionStart);
        else if(action>=0 && action<visible()) {
            focus=action;
            o.spawn=tools()?(group==2?17+action:action>=7?22+action-7:8+action):100+matches[page*pageSize+action];
            noticeUntil=0;
            vrLog("Redux spawn command %d",o.spawn);
            return true;
        }
        return false;
    }
    void toast(Painter& p,bool en,bool vr,bool pad) const {
        const wchar_t* prompt=vr?(en?L"Press left stick   Spawn menu":L"Нажми левый стик   Меню спавна"):
            pad?(en?L"Y   Spawn menu":L"Y   Меню спавна"):(en?L"F4   Spawn menu":L"F4   Меню спавна");
        const wchar_t* failures[][2]={
            {L"Не удалось выполнить",L"Command failed"},
            {L"Освободи место перед собой",L"Find a clear spot"},
            {L"Шаблон недоступен на этой карте",L"Template unavailable on this map"},
            {L"Достигнут лимит объектов",L"Object limit reached"},
            {L"Нет подходящей цели",L"No valid target"},
            {L"Команда сейчас недоступна",L"Command unavailable right now"},
            {L"Ошибка движка при выполнении",L"Engine error"}
        };
        auto text=result==1?(en?L"Done":L"Готово"):result==2?failures[std::clamp(reason,0,6)][en]:prompt;
        auto c=result==2?orange:blue;
        p.box(607,113,386,56,color(0x061d2a,238));
        p.outline({607,113,386,56},1.6f,c);
        p.text(text,800,141,21,c,.5f,360);
    }
    void paint(Painter& p,bool en,bool vr,bool pad,bool floating,int cheats) const {
        if(!floating)p.box(-p.space.left,-p.space.top,p.space.w,p.space.h,color(0x010b13,172));
        p.box(215,80,1170,740,color(0x061620,252));p.outline({215,80,1170,740},1.5f,border);
        p.box(215,80,1170,5,blue);
        p.stack(269,131,blue);
        p.text(en?L"SPAWN MENU":L"МЕНЮ СПАВНА",311,131,31,white,0,276);
        p.outline(searchBox,focus==clear?2:1,focus==clear?white:border);
        bool hasSearch=!query.empty();
        auto hint=hasSearch?wide(query):en?L"Search  /  A-Z, 0-9":L"Поиск  /  A-Z, 0-9";
        p.text(hint.c_str(),623,131,20,hasSearch?white:soft,0,530);
        if(keyFocus<0)p.text(en?L"Keyboard":L"Клавиатура",1248,131,17,blue,1,85);
        if(focus==exit)p.box(closeBox.x,closeBox.y,closeBox.w,closeBox.h,color(0x214054));
        p.line(1312,119,1334,141,3,focus==exit?white:orange);
        p.line(1312,141,1334,119,3,focus==exit?white:orange);
        p.box(247,181,1106,1.5f,border);
        if(keyFocus>=0) {
            auto title=label(group,en)+(en?L"     Results   ":L"     Найдено   ")+std::to_wstring(matches.size());
            p.text(title.c_str(),247,222,22,blue,0,1106);
            for(int i=0;i<40;++i) {
                auto a=keyBox(i);bool picked=i==keyFocus;
                p.box(a.x,a.y,a.w,a.h,picked?color(0x194358):color(0x0d2533));
                p.outline(a,picked?2.f:1.f,picked?white:border);
                wchar_t token[]={wchar_t(keys[i]),0};
                auto caption=i==29?(en?L"Erase":L"Стереть"):i==37?(en?L"Space":L"Пробел"):
                    i==38?(en?L"Clear":L"Очистить"):i==39?L"OK":token;
                p.text(caption,a.x+52,a.y+42,26,i==39?orange:picked?white:blue,.5f,92);
            }
            p.text(en?L"Select OK to view results":L"Выбери OK, чтобы перейти к результатам",800,717,23,soft,.5f);
            return;
        }
        for(int i=0;i<int(sections.size());++i) {
            auto a=category(i);
            bool active=group==i,selected=focus==sectionStart+i;
            auto c=selected?white:active?blue:soft;
            p.box(a.x,a.y,a.w,a.h,active||selected?color(0x16465b):color(0x0b202e));
            if(selected)p.outline(a,2,white);
            if(active)p.box(a.x,a.y,5,a.h,blue);
            p.text(label(i,en).c_str(),a.x+17,a.y+23,20,c,0,190);
            p.text(std::to_wstring(sections[i].count).c_str(),a.x+272,a.y+23,18,c,1,60);
        }
        if(!visible())p.text(en?L"No matches":L"Ничего не найдено",950,408,26,orange,.5f);
        for(int i=0;i<visible();++i) {
            auto a=item(i,tools());bool picked=focus==i;
            int index=page*pageSize+i;
            p.box(a.x,a.y,a.w,a.h,picked?color(0x153648):color(0x0d2533));
            if(picked){p.outline(a,2,blue);p.box(a.x,a.y,5,a.h,blue);}
            auto num=std::to_wstring(index+1);
            p.text(num.c_str(),a.x+30,a.y+28,17,picked?orange:soft,.5f,36);
            p.box(a.x+56,a.y+11,1,a.h-22,border);
            auto caption=tools()?std::wstring(toolName(group==2?i+numTools:i,en)):entries[matches[index]].title;
            if(!tools() && sections[entries[matches[index]].section].key=="Cut")
                caption=cutName(caption,en);
            if(group==1 && vr && i==0)caption=en?L"Physgun    /    Hold RT, launch with LT":L"Физган    /    RT захват, LT бросок";
            if(group==1 && !vr && i==0)caption=en?L"Physgun    /    Hold left to move, right to launch":L"Физган    /    Зажми ЛКМ для захвата, ПКМ для броска";
            if(group==1 && !vr && i==1)caption=en?L"Toolgun    /    Left to remove, right to undo spawn":L"Тулган    /    ЛКМ удалить, ПКМ отменить спавн";
            if(group==1 && i>=7)caption+=((cheats & (1<<(i-7))) ? (en?L"    [ON]":L"    [ВКЛ]") : (en?L"    [OFF]":L"    [ВЫКЛ]"));
            if(caption.size()>30&&!tools()) caption=caption.substr(0,17)+L"..."+caption.substr(caption.size()-10);
            p.text(caption.c_str(),a.x+70,a.y+28,tools()?22:20,white,0,a.w-83);
        }
        if(!tools()) {
            for(int i=0;i<2;++i) {
                auto a=paging[i];bool usable=i?page+1<pages():page>0,picked=usable&&focus==prior+i;
                auto c=usable?(picked?white:blue):dim;
                if(picked)p.box(a.x,a.y,a.w,a.h,color(0x153648));
                p.outline(a,1.5f,picked?blue:border);
                float mid=a.x+a.w*.5f,dx=i?6.f:-6.f;
                p.line(mid-dx,a.y+13,mid+dx,a.y+24,3,c);
                p.line(mid+dx,a.y+24,mid-dx,a.y+35,3,c);
            }
            auto label=std::to_wstring(page+1)+L" / "+std::to_wstring(pages())+
                (en?L"       Results   ":L"       Найдено   ")+std::to_wstring(matches.size());
            p.text(label.c_str(),954,681,20,blue,.5f);
        }
        p.box(247,721,1106,1.5f,border);
        std::wstring detail;
        if(!tools()&&focus>=0&&focus<visible()) {
            const auto& e=entries[matches[page*pageSize+focus]];
            detail=label(e.section,en)+L"   /   "+e.title;
        } else detail=en?L"Redux sandbox    /    Experimental":L"Песочница Redux    /    Экспериментально";
        p.text(detail.c_str(),247,749,20,white,0,1106);
        const wchar_t* keys=vr?(en?L"Right trigger / A   Select     Left stick   Browse     B   Back     L3   Close":L"Правый курок / A   Выбрать     Левый стик   Листать     B   Назад     L3   Закрыть"):
             pad?(en?L"D-pad   Select / page     X   Confirm     Y   Back":L"Крестовина   Выбор / страницы     X   Выбрать     Y   Назад"):
             (en?L"Tab   Category     PgUp / PgDn   Page     Enter   Confirm     F4   Close":L"Tab   Раздел     PgUp / PgDn   Страница     Enter   Выбрать     F4   Закрыть");
        p.text(keys,247,787,18,soft,0,1106);
    }
};
} // namespace

struct ModMenu::State {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> commands,immediate;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> vertices;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> blend,panelBlend;
    ComPtr<ID3D11RasterizerState> raster;
    Font font;
    Canvas space;
    MenuMouse mouse;
    bool main=false,opened=false,pointed=false,pad=false,ready=false;
    float u=-1,v=-1,previousX=-1,previousY=-1;
    unsigned remote=0,held=0;
    int selected=0;
    bool scripts=false,maps=false,redux=false,inArena=false;
    SpawnBrowser browser;
    size_t page=0;
    HMODULE library=nullptr;
    using PadState=DWORD (WINAPI*)(DWORD,XINPUT_STATE*);
    PadState poll=nullptr;
    ULONGLONG nextPad=0;
    ~State() {if(library) FreeLibrary(library);}

    unsigned gamepad() {
        ULONGLONG now=GetTickCount64();
        if(now<nextPad) return 0;
        if(!library) {
            library=LoadLibraryExW(L"xinput1_4.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
            if(library) poll=reinterpret_cast<PadState>(GetProcAddress(library,"XInputGetState"));
        }
        XINPUT_STATE p{};
        if(!poll || poll(0,&p)!=ERROR_SUCCESS) {nextPad=now+1000;return 0;}
        auto bits=p.Gamepad.wButtons;
        // X and Y avoid invoking the highlighted game's A / B actions.
        return (bits&XINPUT_GAMEPAD_DPAD_UP?up:0) |
               (bits&XINPUT_GAMEPAD_DPAD_DOWN?down:0) |
               (inArena && (bits&XINPUT_GAMEPAD_DPAD_LEFT)?previous:0) |
               (inArena && (bits&XINPUT_GAMEPAD_DPAD_RIGHT)?following:0) |
               (bits&XINPUT_GAMEPAD_X?confirm:0) |
               (bits&XINPUT_GAMEPAD_Y?shortcut:0);
    }
    void close() {
        if(opened) vrLog("Mods panel closed");
        opened=false;selected=0;scripts=false;maps=false;redux=false;page=0;browser.keyFocus=-1;
    }
    bool render(ID3D11Texture2D* target,const D3D11_TEXTURE2D_DESC& desc,
                const ModOptions& o,bool vr,int entry,float x,float y,bool floating=false) {
        D3D11_RENDER_TARGET_VIEW_DESC rt{};
        rt.Format=desc.Format;
        if(rt.Format==DXGI_FORMAT_R8G8B8A8_TYPELESS) rt.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        if(rt.Format==DXGI_FORMAT_B8G8R8A8_TYPELESS) rt.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        rt.ViewDimension=desc.SampleDesc.Count==1?D3D11_RTV_DIMENSION_TEXTURE2D:D3D11_RTV_DIMENSION_TEXTURE2DMS;
        ComPtr<ID3D11RenderTargetView> view;
        if(FAILED(device->CreateRenderTargetView(target,&rt,&view))) return false;
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if(FAILED(commands->Map(vertices.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) return false;
        Painter p{font,space,static_cast<Vertex*>(mapped.pData)};
        if(inArena) {
            if(opened)browser.paint(p,o.english,vr,pad,floating,o.cheats);
            else browser.toast(p,o.english,vr,pad);
        }
        else if(opened) p.panel(o,selected,vr,pad,scripts,page,maps,redux);
        else for(int i=0;i<2;++i) p.launch(entry==i,o.english,vr,i!=0);
        if(!vr && !pad && (opened||entry>=0) && x>=0 && y>=0) p.pointer(x,y);
        commands->Unmap(vertices.Get(),0);
        D3D11_VIEWPORT viewport{0,0,float(desc.Width),float(desc.Height),0,1};
        commands->OMSetRenderTargets(1,view.GetAddressOf(),nullptr);
        if(floating){
            constexpr float transparent[4]{};
            commands->ClearRenderTargetView(view.Get(),transparent);
        }
        commands->OMSetBlendState(floating?panelBlend.Get():blend.Get(),nullptr,~0u);
        commands->RSSetState(raster.Get());
        commands->RSSetViewports(1,&viewport);
        UINT stride=sizeof(Vertex),offset=0;
        commands->IASetInputLayout(layout.Get());
        commands->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commands->IASetVertexBuffers(0,1,vertices.GetAddressOf(),&stride,&offset);
        commands->VSSetShader(vs.Get(),nullptr,0);
        commands->PSSetShader(ps.Get(),nullptr,0);
        commands->PSSetSamplers(0,1,sampler.GetAddressOf());
        commands->PSSetShaderResources(0,1,font.view.GetAddressOf());
        commands->Draw(p.n,0);
        ComPtr<ID3D11CommandList> list;
        if(FAILED(commands->FinishCommandList(FALSE,&list))) return false;
        immediate->ExecuteCommandList(list.Get(),TRUE);
        return true;
    }
};

ModMenu::ModMenu()=default;
ModMenu::~ModMenu()=default;

bool ModMenu::init(ID3D11Device* device) {
    state_.reset();
    if(!device) return false;
    auto s=std::make_unique<State>();
    s->device=device;
    device->GetImmediateContext(&s->immediate);
    if(FAILED(device->CreateDeferredContext(0,&s->commands))) return false;
    if(!s->font.load(device,"assets/fonts/") &&
       !s->font.load(device,"../HRMOD_port/app/src/main/assets/fonts/")) {
        vrLog("Mods UI: hr_menu font unavailable");
        return false;
    }
    ComPtr<ID3DBlob> vs,ps;
    auto compile=[&](const char* entry,const char* profile,ID3DBlob** output){
        ComPtr<ID3DBlob> log;
        auto hr=D3DCompile(shader,sizeof shader-1,"Dimobox Mods",nullptr,nullptr,entry,profile,
                           D3DCOMPILE_OPTIMIZATION_LEVEL3,0,output,&log);
        if(FAILED(hr)&&log) vrLog("Mods shader: %s",static_cast<const char*>(log->GetBufferPointer()));
        return SUCCEEDED(hr);
    };
    if(!compile("vs","vs_4_0",&vs) || !compile("ps","ps_4_0",&ps)) return false;
    D3D11_INPUT_ELEMENT_DESC format[]={
        {"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,8,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,16,D3D11_INPUT_PER_VERTEX_DATA,0}};
    if(FAILED(device->CreateVertexShader(vs->GetBufferPointer(),vs->GetBufferSize(),nullptr,&s->vs))||
       FAILED(device->CreatePixelShader(ps->GetBufferPointer(),ps->GetBufferSize(),nullptr,&s->ps))||
       FAILED(device->CreateInputLayout(format,3,vs->GetBufferPointer(),vs->GetBufferSize(),&s->layout))) return false;
    D3D11_BUFFER_DESC b{};b.ByteWidth=capacity*sizeof(Vertex);b.Usage=D3D11_USAGE_DYNAMIC;
    b.BindFlags=D3D11_BIND_VERTEX_BUFFER;b.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    D3D11_BLEND_DESC blend{};
    auto& rt=blend.RenderTarget[0];rt.BlendEnable=TRUE;
    rt.SrcBlend=D3D11_BLEND_SRC_ALPHA;rt.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;rt.SrcBlendAlpha=D3D11_BLEND_ONE;
    rt.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;
    rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN|D3D11_COLOR_WRITE_ENABLE_BLUE;
    D3D11_SAMPLER_DESC samp{};
    samp.AddressU=samp.AddressV=samp.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;samp.MaxAnisotropy=1;
    samp.ComparisonFunc=D3D11_COMPARISON_NEVER;samp.MaxLOD=D3D11_FLOAT32_MAX;
    D3D11_RASTERIZER_DESC rs{};
    rs.CullMode=D3D11_CULL_NONE;rs.FillMode=D3D11_FILL_SOLID;rs.DepthClipEnable=TRUE;
    if(FAILED(device->CreateBuffer(&b,nullptr,&s->vertices)) ||
       FAILED(device->CreateBlendState(&blend,&s->blend)) ||
       FAILED(device->CreateRasterizerState(&rs,&s->raster)) ||
       FAILED(device->CreateSamplerState(&samp,&s->sampler))) return false;
    rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    if(FAILED(device->CreateBlendState(&blend,&s->panelBlend)))return false;
    state_=std::move(s);
    vrLog("Mods UI ready");
    return true;
}

bool ModMenu::open() const { return state_ && state_->opened; }
bool ModMenu::swallowingClick() const { return state_ && state_->mouse.draining; }

bool ModMenu::point(float u,float v,bool held) {
    if(!state_) return false;
    auto& s=*state_;
    s.u=u;s.v=v;s.pointed=true;
    s.remote=(s.remote&~click)|(held?click:0);
    return s.opened || (s.main && s.space.entry(u,v)>=0);
}
void ModMenu::navigate(bool prev,bool next,bool select,bool cancel,bool toggle,float pageStick) {
    if(!state_) return;
    state_->remote=(state_->remote&click)|(prev?up:0)|(next?down:0)|
                   (select?confirm:0)|(cancel?back:0)|(toggle?shortcut:0)|
                   (pageStick<-.6f?previous:0)|(pageStick>.6f?following:0);
}

bool ModMenu::draw(reshade::api::effect_runtime* runtime,ID3D11Texture2D* target,
                   bool mainMenu,bool vr,ModOptions& options,ID3D11Texture2D* spawnSurface) {
    if(!state_) return false;
    auto& s=*state_;
    unsigned input=s.remote;
    bool pointed=s.pointed;
    s.remote=0;s.pointed=false;
    bool arena=!mainMenu && options.reduxActive;
    if(arena!=s.inArena) {
        s.close();s.main=s.ready=false;s.held=0;
        s.mouse={};
        s.inArena=arena;
        s.browser={};
        if(arena) s.browser.noticeUntil=GetTickCount64()+6500;
    }
    if((!mainMenu && !arena) || !target) {
        s.close();s.main=s.ready=false;s.held=0;
        s.mouse={};
        return false;
    }
    if(arena && options.reduxResult) {
        s.browser.result=options.reduxResult;
        s.browser.reason=options.reduxReason;
        options.reduxResult=0;
        s.browser.noticeUntil=GetTickCount64()+2300;
    }
    D3D11_TEXTURE2D_DESC desc{};
    target->GetDesc(&desc);
    if(!desc.Width || !desc.Height) return false;
    s.space.size(float(desc.Width),float(desc.Height));
    D3D11_TEXTURE2D_DESC panelDesc{};
    const bool floating=arena && vr && spawnSurface;
    if(floating){
        spawnSurface->GetDesc(&panelDesc);
        s.space.size(float(panelDesc.Width),float(panelDesc.Height));
    }
    if(!s.main && mainMenu) vrLog("Mods and maps buttons visible");
    s.main=mainMenu;
    float u=pointed?s.u:-1,v=pointed?s.v:-1;
    bool focused=true,mouseHeld=false;
    unsigned pad=0,textKey=0;
    if(runtime) {
        auto hwnd=static_cast<HWND>(runtime->get_hwnd());
        focused=hwnd && GetForegroundWindow()==hwnd && !IsIconic(hwnd);
        if(focused) {
            auto key=[&](unsigned code) {return runtime->is_key_down(code) ||
                runtime->is_key_pressed(code) || (GetAsyncKeyState(code)&0x8000);};
            if(mainMenu && key(VK_F3)) input|=shortcut;
            if(key(VK_F4)) input|=mapsKey;
            if(key(VK_ESCAPE)) input|=back;
            if(key(VK_UP)||(!arena&&key(VK_LEFT))) input|=up;
            if(key(VK_DOWN)||(!arena&&key(VK_RIGHT))) input|=down;
            if(key(VK_RETURN)||(!arena&&key(VK_SPACE))) input|=confirm;
            if(arena && s.opened) {
                if(key(VK_PRIOR)||key(VK_LEFT))input|=previous;
                if(key(VK_NEXT)||key(VK_RIGHT))input|=following;
                if(key(VK_TAB))input|=categoryKey;
                if(!vr && s.ready) {
                    unsigned vk=runtime->last_key_pressed();
                    if(vk && vk<256 && runtime->is_key_pressed(vk)) textKey=vk;
                }
            }
            if(!vr && !pointed && (!arena||s.opened||s.mouse.draining)) {
                // block_input_next_frame freezes the game's GetCursorPos and
                // suppresses its attempts to recenter. Read the overlay instead.
                uint32_t px=0,py=0;
                runtime->get_mouse_cursor_position(&px,&py);
                RECT rc{};
                bool inside=GetClientRect(hwnd,&rc) &&
                    MenuMouse::normalize(px,py,rc.right,rc.bottom,u,v);
                bool left=runtime->is_mouse_button_down(0)||runtime->is_mouse_button_pressed(0)||
                          (GetAsyncKeyState(VK_LBUTTON)&0x8000);
                mouseHeld=left||runtime->is_mouse_button_down(1)||(GetAsyncKeyState(VK_RBUTTON)&0x8000);
                if(inside && left)input|=click;
            }
            if(!vr) {pad=s.gamepad();input|=pad;}
        }
    }
    const float x=u*s.space.w-s.space.left,y=v*s.space.h-s.space.top;
    const bool moved=std::abs(s.previousX-x)>.75f || std::abs(s.previousY-y)>.75f;
    if(moved) {s.previousX=x;s.previousY=y;}
    if((moved || (input&click)) && u>=0 && v>=0)s.pad=false;
    const bool interactive=focused || vr;
    int entry=interactive && mainMenu?s.space.entry(u,v):-1;
    unsigned pressed=s.ready && interactive ? input&~s.held : 0;
    s.ready=interactive;s.held=input;
    if(pressed&pad) s.pad=true;
    const bool wasOpen=s.opened;
    if(arena) {
        if(s.opened && ((pressed&(shortcut|mapsKey))||((pressed&back)&&s.browser.keyFocus<0)))s.close();
        else if(!s.opened && (pressed&(shortcut|mapsKey))) {
            s.opened=true;
            s.browser.sync(options);
            s.browser.noticeUntil=0;
            vrLog("Redux spawn panel opened in %s, catalog=%u",vr?"VR":"PC",unsigned(options.catalog.size()));
        } else if(s.opened && s.browser.act(options,pressed,textKey,x,y,moved))s.close();
        bool capture=s.mouse.capture(wasOpen||s.opened,!vr && mouseHeld);
        if(runtime && focused && capture)runtime->block_input_next_frame();
        if(!s.opened && GetTickCount64()>=s.browser.noticeUntil)return false;
        if(floating && !s.opened)s.space.size(float(desc.Width),float(desc.Height));
        if(!s.render(floating && s.opened?spawnSurface:target,
                     floating && s.opened?panelDesc:desc,options,vr,-1,x,y,floating && s.opened)) {
            vrLog("Redux spawn panel render failed");
            s.close();
        }
        return s.opened;
    }
    const bool canLaunch=options.sandbox && (options.assetsMaps||s.redux);
    const int requested=(pressed&mapsKey)?1:(pressed&shortcut)?0:
                        (!s.opened && (pressed&(click|confirm)))?entry:-1;
    if(s.opened && ((pressed&back) || (pressed&pad&shortcut) || requested==int(s.maps))) s.close();
    else if(requested>=0) {
        s.opened=true;s.scripts=false;s.page=0;s.maps=requested==1;
        s.redux=s.maps && !options.assetsMaps && !options.range;
        s.selected=!s.maps?0:options.sandbox?2:tabId;
        vrLog("%s panel opened in %s",s.maps?"Maps":"Mods",vr?"VR":"PC");
    } else if(s.opened) {
        const bool tabsVisible=!s.maps && !options.scripts.empty();
        if(!tabsVisible) s.scripts=false;
        const size_t last=tabsVisible?(options.scripts.size()-1)/pageSize:0;
        s.page=std::min(s.page,last);
        const int count=s.scripts?scriptCount(options,s.page):4;
        // Keep focus on usable actions, even when maps disappear or pages change.
        int order[8]{},total=0,hover=-1;
        auto add=[&](int id,Area a) {
            order[total++]=id;
            if(a.contains(x,y)) hover=id;
        };
        if(s.maps) {
            if(canLaunch) {
                if(s.redux && options.reduxMaps) {
                    for(int i=0;i<4;++i)add(i<2?i+2:firstImport+i-2,smallMap(i));
                } else for(int i=0;i<2;++i)add(i+2,mapCards[i]);
            } else if(!options.sandbox) add(tabId,configureMaps);
            if(!s.redux && options.sandbox && options.range)add(10,configureMaps);
            if(options.assetsMaps||options.range)add(!s.redux,engines[!s.redux]);
            add(s.redux,engines[s.redux]);
        } else for(int i=0;i<count;++i) {
            if(!s.scripts && i>=2 && (!options.sandbox || (i==2 && !options.assetsMaps && !options.range)))continue;
            add(i,s.scripts?scriptRow(i):buttons[i]);
        }
        if(s.scripts && s.page>0) add(prevPage,pages[0]);
        if(s.scripts && s.page<last) add(nextPage,pages[1]);
        if(tabsVisible) add(tabId,tabs[s.scripts?0:1]);
        add(closeId,buttons[closeId]);
        if(hover>=0 && moved && !(pressed&(up|down|confirm))) s.selected=hover;
        int idx=int(std::find(order,order+total,s.selected)-order);
        if(idx==total) idx=0;
        if(pressed&(up|down)) idx=(idx+((pressed&up)?total-1:1))%total;
        s.selected=order[idx];
        const int action=(pressed&click)?hover:((pressed&confirm)?s.selected:-1);
        if(s.maps && action==10 && !s.redux && options.range && options.sandbox){
            options.map=7;s.close();
        } else if(s.maps && action>=firstImport && action<firstImport+2) {
            options.map=5+action-firstImport;
            s.close();
            vrLog("Mods import selection map=%d",options.map);
        } else if(action==tabId) {
            if(s.maps) {s.maps=false;s.selected=1;}
            else {s.scripts=!s.scripts;s.selected=0;}
        } else if(action==prevPage || action==nextPage) {
            if(action==prevPage) --s.page;else ++s.page;
            s.selected=0;
        } else if(action==closeId) s.close();
        else if(action>=0 && action<count) {
            s.selected=action;
            if(s.scripts) {
                auto i=s.page*pageSize+action;
                auto& enabled=options.scripts[i].second;
                enabled=!enabled;
                vrLog("Mods: script %u enabled=%d",unsigned(i),enabled);
            } else {
                if(s.maps && action<2) {
                    s.redux=action!=0;
                    s.selected=options.sandbox?2:tabId;
                } else if(s.maps && canLaunch) {
                    options.map=action-1+(s.redux?2:0);
                    s.close();
                } else if(action==0) {
                    if(options.assetsHL2 || options.hl2) options.hl2=!options.hl2;
                } else if(action==1) {
                    options.sandbox=!options.sandbox;
                } else if(options.sandbox) {
                    s.maps=true;
                    s.redux=action==3;
                    s.selected=2;
                    vrLog("Maps panel opened in %s, engine=%s",vr?"VR":"PC",s.redux?"Redux":"Dimobox");
                }
                vrLog("Mods selection row=%d HL2=%d sandbox=%d map=%d",action,options.hl2,options.sandbox,options.map);
            }
        }
    }
    bool capture=s.mouse.capture(wasOpen||s.opened||entry>=0,!vr && mouseHeld);
    if(runtime && focused && capture)runtime->block_input_next_frame();
    if(!s.render(target,desc,options,vr,entry,x,y)) {
        vrLog("Mods render failed");
        state_.reset();
        return false;
    }
    return s.opened;
}

