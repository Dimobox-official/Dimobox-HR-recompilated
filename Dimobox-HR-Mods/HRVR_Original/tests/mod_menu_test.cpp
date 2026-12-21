// Isolated D3D11 test. No keyboard events, script execution or writes to user settings.
#include "mod_menu.hpp"
#include "tracking.hpp"
#include <wrl/client.h>
#include <algorithm>
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <vector>

using Microsoft::WRL::ComPtr;
void vrLog(const char* fmt,...) {
    va_list ap;va_start(ap,fmt);std::vprintf(fmt,ap);va_end(ap);std::puts("");
}
int main(int argc,char** argv) {
    // Use the client size, not the back buffer or the window's screen origin.
    MenuMouse mouse;
    float u=0,v=0;
    assert(mouse.normalize(960,540,1280,720,u,v) && u==.75f && v==.75f);
    assert(mouse.normalize(720,405,1920,1080,u,v) && u==.375f && v==.375f);
    assert(!mouse.normalize(uint32_t(-32),1,1280,720,u,v) && u<0 && v<0);
    assert(!mouse.normalize(10,720,1280,720,u,v));
    assert(!mouse.normalize(0,0,0,0,u,v));
    assert(mouse.capture(true,false) && !mouse.draining);
    assert(mouse.capture(true,true) && mouse.draining);
    assert(mouse.capture(false,true)); // a click already dismissed the panel
    assert(!mouse.capture(false,false) && !mouse.capture(false,true));
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&device,nullptr,&context)));
    ModMenu ui;
    assert(ui.init(device.Get()));
    ModOptions opts;
    constexpr int W=1600,H=900;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=W;desc.Height=H;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> texture,read;
    ComPtr<ID3D11RenderTargetView> view;
    assert(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&texture)));
    assert(SUCCEEDED(device->CreateRenderTargetView(texture.Get(),nullptr,&view)));
    desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    assert(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&read)));
    D3D11_VIEWPORT viewport{10,12,460,340,0,1};
    context->RSSetViewports(1,&viewport);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
    bool vr=false;
    auto frame=[&](bool main=true) {
        float color[4]={.105f,.125f,.160f,1};
        context->ClearRenderTargetView(view.Get(),color);
        return ui.draw(nullptr,texture.Get(),main,vr,opts);
    };
    auto image=[&](int arg) {
        context->CopyResource(read.Get(),texture.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        assert(SUCCEEDED(context->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)));
        std::vector<uint32_t> pixels(W*H);
        for(int y=0;y<H;++y)
            std::memcpy(&pixels[y*W],static_cast<const unsigned char*>(mapped.pData)+mapped.RowPitch*y,W*4);
        context->Unmap(read.Get(),0);
        if(arg>0 && arg<argc) {
            FILE* f=std::fopen(argv[arg],"wb");assert(f);
            BITMAPFILEHEADER fh{};BITMAPINFOHEADER ih{};
            fh.bfType=0x4d42;fh.bfOffBits=sizeof(fh)+sizeof(ih);fh.bfSize=fh.bfOffBits+pixels.size()*4;
            ih.biSize=sizeof(ih);ih.biWidth=W;ih.biHeight=-H;ih.biPlanes=1;ih.biBitCount=32;
            std::fwrite(&fh,sizeof(fh),1,f);std::fwrite(&ih,sizeof(ih),1,f);
            std::fwrite(pixels.data(),4,pixels.size(),f);std::fclose(f);
        }
        return pixels;
    };
    auto click=[&](float x,float y) {
        ui.point(x/W,y/H,true);frame();
        ui.point(x/W,y/H,false);frame();
    };
    assert(!frame(false));
    auto clear=image(0);
    assert(!frame());
    auto entry=image(1);
    assert(clear[0]==entry[0] && clear[721*W+1260]!=entry[721*W+1260]);
    assert(clear[800*W+1260]!=entry[800*W+1260]);
    for(int y:{725,794}) {
        for(int x:{1100,1380}) {
            assert(clear[y*W+x]==entry[y*W+x]);
            assert(!ui.point(float(x)/W,float(y)/H,false));
        }
        for(int x:{1114,1365}) {
            assert(clear[y*W+x]!=entry[y*W+x]);
            assert(ui.point(float(x)/W,float(y)/H,false));
        }
    }
    for(int y:{690,759,827}) {
        assert(clear[y*W+1240]==entry[y*W+1240]);
        assert(!ui.point(1240.f/W,float(y)/H,false));
    }
    assert(ui.point(.75f,800.f/H,false));frame();
    click(1200,800);assert(ui.open());
    click(502,400);click(1020,400);assert(ui.open()&&!opts.map&&!opts.sandbox);
    auto locked=image(6);
    click(680,614);assert(ui.open());
    click(1187,205);assert(!ui.open());
    assert(!ui.point(.3f,.5f,false));
    assert(ui.point(.75f,.8f,true));
    assert(frame() && ui.open());
    ui.point(445.f/W,333.f/H,true);frame();
    assert(!opts.hl2);
    ui.point(-1,-1,false);frame();
    click(780,325);assert(opts.hl2);
    click(880,585);assert(!opts.map && ui.open());
    click(988,448);assert(opts.sandbox);
    auto panel=image(2);assert(panel!=entry);
    click(540,600);assert(ui.open()&&!opts.map);
    click(510,400);assert(!ui.open() && opts.map==1);opts.map=0;
    click(1200,805);assert(ui.open());
    auto maps=image(5);assert(maps!=locked && maps!=panel);
    click(502,438);assert(!ui.open() && opts.map==1);opts.map=0;
    vr=true;
    click(1220,805);assert(ui.open());
    ui.navigate(false,true,false,false,false);frame();frame();
    ui.navigate(false,false,true,false,false);frame();frame();
    assert(!ui.open() && opts.map==2);opts.map=0;
    click(1220,805);click(1041,430);assert(!ui.open() && opts.map==2);opts.map=0;
    ui.navigate(false,false,false,false,true);assert(frame());frame();
    click(950,599);assert(ui.open()&&!opts.map);
    click(950,420);assert(!ui.open() && opts.map==4);opts.map=0;
    opts.reduxMaps=true;
    for(int i=0;i<4;++i) {
        click(1220,805);click(1020,304);
        assert(ui.open()&&!opts.map);
        if(!i)image(7);
        click(i%2?1020.f:590.f,i<2?407.f:524.f);
        assert(!ui.open()&&opts.map==3+i);opts.map=0;
    }
    click(1220,805);
    auto nav=[&](bool next) {
        ui.navigate(false,next,!next,false,false);frame();frame();
    };
    nav(true);nav(true);nav(false); // Select the Redux tab.
    nav(true);nav(true);nav(true);nav(false);
    assert(!ui.open()&&opts.map==6);opts.map=0;
    opts.reduxMaps=false;
    opts.range=true;click(1220,805);click(660,613);assert(opts.map==7&&!ui.open());
    opts.map=0;opts.range=false;
    click(1188,726);assert(ui.open());
    opts.scripts={{L"Dark city",true},{L"Режим призрака",false},{L"Skyline",false},
        {L"Резерв",true},{L"Мод с очень длинным именем, которое не должно наползать на соседний текст",false}};
    click(925,211);
    auto scripts=image(3);
    click(518,320);assert(!opts.scripts[0].second);
    click(1183,598);click(518,320);assert(opts.scripts[4].second);
    click(422,608);
    ui.navigate(false,true,false,false,false);frame();frame();
    ui.navigate(false,false,true,false,false);frame();frame();
    assert(opts.scripts[1].second);
    click(690,202);assert(opts.hl2);
    opts.english=true;frame();auto english=image(4);assert(scripts!=english);
    opts.assetsHL2=opts.assetsMaps=false;
    click(588,328);click(588,328);assert(!opts.hl2);
    click(588,452);assert(!opts.sandbox);
    click(510,576);assert(!opts.map);
    click(1190,205);assert(!ui.open());
    click(1220,805);click(500,400);click(1000,400);assert(ui.open() && !opts.map);
    click(1190,205);assert(!ui.open());
    click(1188,726);assert(ui.open());click(588,452);
    assert(opts.sandbox); // Redux sandbox works without Dimobox archives.
    click(510,576);assert(!opts.map&&ui.open());
    click(950,599);click(510,415);assert(opts.map==3&&!ui.open());opts.map=0;
    click(1188,726);assert(ui.open());
    ui.navigate(false,false,false,true,false);frame();assert(!ui.open());
    frame();
    click(1188,726);assert(ui.open());
    assert(!frame(false) && !ui.open());
    assert(image(0)==clear);
    opts.english=false;
    opts.reduxActive=true;
    constexpr const char* sections[]={"Enemies","Props","DLC props","Pickups","Items","Models","Lights","Other"};
    for(int i=0;i<1155;++i)opts.catalog.emplace_back(sections[i%8],"scenery_object_identification_very_long_"+std::to_string(i));
    opts.catalog.emplace_back("Unavailable","unsafe");
    for(auto key:{
        "chick_test_01_a",
        "gorilla_melee_color_1",
        "gorilla_melee_color_2",
        "gorilla_melee_color_3",
        "gorilla_melee_color_4",
        "gorilla_melee_color_5",
        "gorilla_melee_test",
        "kazaam_test_01_a",
        "zombie_1",
        "zombie_2",
        "zombie_3",
        "zombie_fast_1",
        "zombie_fast_2",
        "zombie_spitter_1",
        "zombie_spitter_2",
        "zombie_suicider_1",
        "zombie_suicider_2"
    }) opts.catalog.emplace_back("Cut",key);
    auto inGame=[&](bool toggle,bool select=false,float page=0.f) {
        ui.navigate(false,false,select,false,toggle,page);
        frame(false);frame(false);
    };
    auto hit=[&](float x,float y) {
        assert(ui.point(x/W,y/H,true));frame(false);
        ui.point(x/W,y/H,false);frame(false);
    };
    frame(false);inGame(true);assert(ui.open());
    image(8);
    // Last section must not alias paging or a blocked slot.
    hit(330,681);image(11);inGame(false,false,1);image(12);
    hit(770,215);
    assert(opts.spawn==1270&&!ui.open());opts.spawn=0;
    inGame(true);hit(330,681);hit(770,215);
    assert(opts.spawn==1256&&!ui.open());opts.spawn=0;
    inGame(true);hit(330,214);
    inGame(false,false,1);inGame(false,true);
    assert(opts.spawn==114&&!ui.open());opts.spawn=0;
    opts.reduxResult=1;frame(false);assert(!opts.reduxResult);
    inGame(true);hit(330,355); // Enemies section, rank 1 is catalog index 8.
    hit(1030,210);assert(opts.spawn==108&&!ui.open());opts.spawn=0;
    inGame(true);hit(330,214);hit(880,130);image(10);
    // Search for 987 on the Touch keyboard, retaining the original spawn ID.
    hit(1175,300);hit(1065,300);hit(951,300);hit(1295,580);
    hit(770,215);assert(opts.spawn==1087&&!ui.open());opts.spawn=0;
    opts.reduxActive=false;frame(false);
    opts.catalog={{"Unavailable","blocked"},{"Enemies","visible"},{"Unavailable","blocked2"},{"Props","lamp"}};
    opts.reduxActive=true;frame(false);
    // Touch L3 held through draw, head-anchored right ray at the first
    // selectable tile. A trigger already pressed at entry must be released.
    tracking::ArenaInput touch;
    VrHand left{},right{};
    VrPose head{};head.ok=true;
    right.aim=head;
    right.aim.p[0]=(770.f-W/2)*tracking::menuDistance*1.18f/H;
    right.aim.p[1]=(H/2-215.f)*tracking::menuDistance*1.18f/H;
    auto touchFrame=[&](unsigned t){
        touch.update(true,ui.open(),left,right,t);
        float u=-1,v=-1;
        assert(tracking::project(tracking::pointerRay(head,right.aim,true,0),float(W)/H,95,true,u,v,true));
        ui.navigate(false,false,false,false,touch.toggle);
        ui.point(u,v,right.trigger>.6f && !touch.blockClick);
        frame(false);
    };
    left.click=true;right.trigger=1;
    touchFrame(100);touchFrame(115);assert(ui.open()&&!opts.spawn);
    left.click=false;right.trigger=0;
    touchFrame(130);right.trigger=1;touchFrame(145);
    assert(opts.spawn==101&&!ui.open());opts.spawn=0;
    right.trigger=0;touchFrame(160);
    inGame(true);hit(1030,210);assert(opts.spawn==103&&!ui.open());opts.spawn=0;
    vr=false;
    inGame(true);hit(330,271);image(9);
    hit(770,215);assert(opts.spawn==8&&!ui.open());opts.spawn=0;
    inGame(true);hit(770,565);assert(opts.spawn==14&&!ui.open());opts.spawn=0;
    inGame(true);hit(770,618);assert(opts.spawn==22&&!ui.open());opts.spawn=0;
    inGame(true);hit(770,681);assert(opts.spawn==23&&!ui.open());opts.spawn=0;
    inGame(true);assert(ui.open());
    hit(330,310);hit(770,215);assert(opts.spawn==17&&!ui.open());opts.spawn=0;
    inGame(true);hit(770,464);assert(opts.spawn==21&&!ui.open());opts.spawn=0;
    inGame(true);
    opts.reduxActive=false;assert(!frame(false) && !ui.open());
    inGame(true);assert(!ui.open()&&!opts.spawn);
    assert(image(0)==clear);
    for(auto size:{std::pair<int,int>{2756,1133},{1024,768},{960,540}}) {
        desc.Width=size.first;desc.Height=size.second;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.BindFlags=D3D11_BIND_RENDER_TARGET;
        desc.CPUAccessFlags=0;desc.Usage=D3D11_USAGE_DEFAULT;
        ComPtr<ID3D11Texture2D> resized;
        assert(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&resized)));
        assert(!ui.draw(nullptr,resized.Get(),true,true,opts));
        float s=std::min(size.first/1600.f,size.second/900.f);
        assert(!ui.point(.02f,.25f,false));
        for(float offset:{275.f,344.f}) {
            assert(!ui.point(.5f+300*s/size.first,.5f+offset*s/size.second,false));
            assert(!ui.point(.5f+580*s/size.first,.5f+offset*s/size.second,false));
        }
        assert(!ui.point(.5f+440*s/size.first,.5f+309*s/size.second,false));
        assert(ui.point(.5f+440*s/size.first,.5f+350*s/size.second,false));
        assert(ui.point(.5f+440*s/size.first,.5f+270*s/size.second,true));
        assert(ui.draw(nullptr,resized.Get(),true,true,opts));
        assert(!ui.draw(nullptr,resized.Get(),false,true,opts));
    }
    D3D11_PRIMITIVE_TOPOLOGY topology;
    context->IAGetPrimitiveTopology(&topology);assert(topology==D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
    UINT count=1;D3D11_VIEWPORT after{};context->RSGetViewports(&count,&after);
    assert(count==1 && after.Width==460 && after.TopLeftX==10);
    puts("Mods D3D11 WARP passed: focus, pointer, scripts, both engines, missing assets, spawn catalog and tools.");
}
