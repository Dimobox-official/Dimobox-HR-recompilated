// From HRVR_Original, pass optional PC and headset contact-sheet BMP paths.
#include "hl2_models.hpp"
#include "hero.hpp"
#include "motion.hpp"
#include <wrl/client.h>
#include "room_light.hpp"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <vector>
using Microsoft::WRL::ComPtr;

void vrLog(const char* fmt,...) {
    va_list args;
    va_start(args,fmt);std::vfprintf(stderr,fmt,args);va_end(args);
    std::fputc('\n',stderr);
}
static void check(bool result,const char* name) {
    if(!result) { std::fprintf(stderr,"FAILED: %s\n",name);std::exit(1); }
}
constexpr UINT W=448,H=252;
struct Frame {
    int pixels=0;
    std::vector<uint32_t> bgra;
};
struct Sheet {
    std::vector<uint32_t> image=std::vector<uint32_t>(16*W*H,0xff121820);
    void add(int i,const Frame& frame) {
        for(UINT y=0;y<H-1;++y) {
            auto* p=image.data()+(H*(i/4)+y)*4*W+(i%4)*W;
            std::copy_n(frame.bgra.data()+y*W,W-1,p);
        }
    }
    void save(const char* path) {
        BITMAPFILEHEADER outer{};
        BITMAPINFOHEADER info{};
        outer.bfType=0x4d42;
        outer.bfOffBits=sizeof(outer)+sizeof(info);
        outer.bfSize=outer.bfOffBits+DWORD(4*image.size());
        info.biSize=sizeof(info);info.biPlanes=1;
        info.biWidth=W*4;info.biHeight=-int(H*4);info.biBitCount=32;
        FILE* file=std::fopen(path,"wb");
        check(file!=nullptr,"open preview BMP");
        std::fwrite(&outer,sizeof outer,1,file);std::fwrite(&info,sizeof info,1,file);
        check(std::fwrite(image.data(),4,image.size(),file)==image.size(),"write BMP");
        check(!std::fclose(file),"close preview BMP");
    }
};

int main(int argc,char** argv) {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx,deferred;
    check(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&device,nullptr,&ctx)),"D3D11 WARP");
    check(SUCCEEDED(device->CreateDeferredContext(0,&deferred)),"deferred context");
    Hl2Models guns;
    check(!guns.init(device.Get(),"missing-directory")&&!guns.has(1),"absent pack");
    check(guns.init(device.Get(),".."),"HVM and HVA models, skins, shaders");
    check(!guns.has(0)&&!guns.has(14)&&!guns.has(-1),"invalid slot IDs");
    if(argc>3)check(guns.loadRigs(device.Get(),argv[3]),"VR cache import");
    Hero hero;
    check(hero.init(device.Get(),".."),"Fletcher mesh");

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=W;desc.Height=H;desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target,read,depth;
    ComPtr<ID3D11RenderTargetView> view;
    ComPtr<ID3D11DepthStencilView> dsv;
    check(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&target)),"target");
    check(SUCCEEDED(device->CreateRenderTargetView(target.Get(),nullptr,&view)),"view");
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    check(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&read)),"readback");
    desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    desc.Format=DXGI_FORMAT_D32_FLOAT;desc.CPUAccessFlags=0;
    check(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&depth)),"depth");
    check(SUCCEEDED(device->CreateDepthStencilView(depth.Get(),nullptr,&dsv)),"depth view");
    ComPtr<ID3D11RasterizerState> raster;
    D3D11_RASTERIZER_DESC rs{};
    rs.FillMode=D3D11_FILL_SOLID;rs.CullMode=D3D11_CULL_NONE;rs.DepthClipEnable=TRUE;
    check(SUCCEEDED(device->CreateRasterizerState(&rs,&raster)),"rasterizer");
    ComPtr<ID3D11Buffer> camera;
    D3D11_BUFFER_DESC b{};b.ByteWidth=64;b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    check(SUCCEEDED(device->CreateBuffer(&b,nullptr,&camera)),"camera");
    VrFrame f{};
    GloveInfo info;
    f.head.ok=true;
    auto render=[&](int side=0,float z=1.f,bool hand=false) {
        const float tangent=info.flat?std::tan(22.f/tracking::deg):.53f;
        const float shift=info.flat?0:side?.032f:-.032f;
        float c[16]={shift,0,0,float(H)/(W*tangent), 1,0,0,1.f/tangent, 0,1,0,0, 0,0,-1,0};
        const float bg[]={.002f,.004f,.009f,1};
        D3D11_VIEWPORT viewport{0,0,float(W),float(H),0,1};
        deferred->ClearRenderTargetView(view.Get(),bg);
        deferred->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,z,0);
        deferred->OMSetRenderTargets(1,view.GetAddressOf(),dsv.Get());
        deferred->RSSetState(raster.Get());
        deferred->RSSetViewports(1,&viewport);
        deferred->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        deferred->UpdateSubresource(camera.Get(),0,nullptr,c,0,0);
        deferred->VSSetConstantBuffers(0,1,camera.GetAddressOf());
        deferred->PSSetShaderResources(7,1,&info.sceneLight);
        if(hand) {
            hero.draw(deferred.Get(),f,info.mainHand,info,true);
            if(info.twoHand) hero.draw(deferred.Get(),f,1-info.mainHand,info,true);
        }
        guns.draw(deferred.Get(),f,info,true,&hero);
        ComPtr<ID3D11CommandList> cmds;
        check(SUCCEEDED(deferred->FinishCommandList(FALSE,&cmds)),"record eye");
        ctx->ExecuteCommandList(cmds.Get(),TRUE);
        ctx->CopyResource(read.Get(),target.Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        check(SUCCEEDED(ctx->Map(read.Get(),0,D3D11_MAP_READ,0,&map)),"read eye");
        Frame result;
        result.bgra.reserve(W*H);
        for(UINT y=0;y<H;++y) {
            const auto* row=reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(map.pData)+y*map.RowPitch);
            result.bgra.insert(result.bgra.end(),row,row+W);
            for(UINT x=0;x<W;++x) if(row[x]!=result.bgra[0]) ++result.pixels;
        }
        ctx->Unmap(read.Get(),0);
        return result;
    };
    TestRoomLight room(device.Get());
    auto verifyLight=[&](const Frame& base,int side=0) {
        check(room.affects(info,render,base,side),"room tint affects weapon pixels");
    };
    if(argc>3 && GetFileAttributesA((std::string(argv[3])+"/dimobox_iw51.dat").c_str())!=INVALID_FILE_ATTRIBUTES){
        check(guns.loadIW5(device.Get(),argv[3]),"load local MW3");
        iw5::ready=true;
        Sheet pc[2],xr[2];
        for(int n=0;n<iw5::size;n++){
            info={};info.selectedId=iw5::first+n;info.hl2Weapon=iw5::items[n].model;
            info.hudTimeMs=3000*n+2000;info.ammo=1;info.drawGun=true;info.flat=true;
            render();info.hudTimeMs+=1200;auto held=render();
            check(held.pixels>200,"MW3 PC");pc[n/16].add(n%16,held);verifyLight(held);
            info.sprint=1;check(render().bgra!=held.bgra,"MW3 sprint");info.sprint=0;
            info.reloadProgress=.38f;check(render().bgra!=held.bgra,"MW3 reload");info.reloadProgress=-1;
            f.hand[1].aim=f.hand[1].grip=motion::basis({-.19f,-.015f,-.76f},{1,0,0},{0,1,0});
            info.flat=false;
            auto left=render(),right=render(1);
            check(left.pixels>150 && left.bgra!=right.bgra,"MW3 stereo");
            xr[n/16].add(n%16,left);verifyLight(left);verifyLight(right,1);
            info.loadPhase=1;
            check(left.bgra!=render().bgra,"MW3 detached magazine");
            info.loadPhase=2;info.pull=1;
            if(left.bgra==render().bgra && info.selectedId!=56){
                f.hand[1].aim=f.hand[1].grip=motion::basis({.19f,-.21f,-.59f},{-1,0,0},{0,.6f,.8f});
                auto reversed=render();info.pull=0;
                check(reversed.bgra!=render().bgra,"MW3 slide on opposite face");
            }
            info.loadPhase=0;info.pull=0;
            auto plain=render();
            info.optic=1+n%4;info.sensor=true;
            check(plain.bgra!=render().bgra,"mounted optics and sensor");
        }
        pc[0].save("build/iw5-pc.bmp");pc[1].save("build/iw5-pc2.bmp");
        xr[0].save("build/iw5-vr.bmp");xr[1].save("build/iw5-vr2.bmp");
        std::puts("IW5 PC and VR passed for all 25 models");
    }
    if(guns.hasTool(1)){
        info={};info.mainHand=1;info.hl2Weapon=10;info.selectedId=WeaponCatalog::physgun;
        info.drawGun=true;info.flat=true;
        auto pc=render();verifyLight(pc);check(pc.pixels>400,"local GMod physgun on PC");
        info.flat=false;
        f.hand[1].grip=f.hand[1].aim=motion::basis({-.27f,-.035f,-.84f},{1,0,0},{0,1,0});
        auto left=render(),right=render(1);
        verifyLight(left);verifyLight(right,1);
        check(left.pixels>400 && left.bgra!=right.bgra,"local GMod tracked physgun");
        info.selectedId=10;
        auto gravity=render();
        check(left.bgra!=gravity.bgra,"physgun distinct from gravity gun");
        if(argc>3 && guns.hasTool(3)){
            // View the left side. The body occludes the handle from the right.
            auto saved=f.hand[1];
            f.hand[1].grip=f.hand[1].aim=motion::basis({.27f,-.035f,-.84f},{-1,0,0},{0,1,0});
            info.twoHand=true;
            for(int key:{10,WeaponCatalog::physgun}){
                info.selectedId=key;
                info.pull=0;auto idle=render(),idleRight=render(1);
                info.pull=1;auto pulled=render(),pulledRight=render(1);
                check(idle.bgra!=pulled.bgra && idleRight.bgra!=pulledRight.bgra,
                    key==10?"gravity lever moves in stereo":"physgun lever moves in stereo");
                int k=key==10?0:2;
                Sheet pair;pair.add(k,idle);pair.add(k+1,pulled);
                pair.save(key==10?"build/gravity-lever.bmp":"build/phys-lever.bmp");
            }
            f.hand[1]=saved;info.twoHand=false;info.pull=0;
        }
        Sheet tools;tools.add(0,pc);tools.add(1,left);tools.add(2,right);tools.add(3,gravity);
        info.selectedId=WeaponCatalog::physgun;
        f.hand[1].grip=motion::basis({-.27f,-.035f,-.84f},{.13f,1,0},{-1,.13f,0});
        tools.add(4,render(0,1.f,true));
        tools.save("build/physgun614.bmp");
        info={};
        std::puts("GMod physgun PC + both VR eyes passed");
    }
    if(guns.hasTool(2)){
        info={};info.flat=true;info.sandboxTool=2;
        auto tool=render();verifyLight(tool);
    }
    Sheet desktop,vr;
    for(int id=1;id<=13;++id) {
        check(guns.has(id),"complete collection");
        info={};info.hl2Weapon=id;info.hudTimeMs=2000*id;
        info.flat=true;
        render(); // let the draw animation finish before sampling the idle pose
        info.hudTimeMs+=1500;
        Frame pc=render();
        desktop.add(id-1,pc);verifyLight(pc);
        info.sprint=1;auto running=render();
        check(running.bgra!=pc.bgra && running.pixels>260,"sprint pose visible");
        info.sprint=0;
        info.shotAge=.032f;
        Frame shot=render();
        if(id==1) desktop.add(13,shot);
        info.shotAge=10;
        if(id<=7) {
            info.reloadProgress=.46f;
            auto reloading=render();
            check(pc.bgra!=reloading.bgra,"flat reload animation");
            if(id==2||id==5) desktop.add(id==2?14:15,reloading);
            info.reloadProgress=-1;
        }
        float length=guns.muzzle(id);
        bool club=id==9||id==12;
        float distance=std::max(id==7?.72f:.32f,length*1.14f);
        tracking::Vec palm{-.032f-.33f*length,-.024f,-distance};
        auto& main=f.hand[1];
        main.aim=motion::basis(palm,{1,0,0},{0,1,0});
        main.grip=club?main.aim:motion::basis(palm,{.13f,1,0},{-1,.13f,0});
        info.flat=false;info.slot=club?3:1;info.drawGun=!club;
        info.twoHand=motion::frontGrip(info.slot,id).reach>0;
        motion::Motion pose;
        pose.info=info;
        pose.hands[1].valid=true;
        pose.hands[1].dir={1,0,0};
        f.hand[0].grip=main.grip;
        pose.fitToGun(f);
        info.ammo=5;
        auto left=render(),right=render(1);
        verifyLight(left);verifyLight(right,1);
        if(argc>3 && id<=7){
            if(id==2){
                info.spin=.31f;
                check(render().bgra!=left.bgra && render(1).bgra!=right.bgra,"revolver spins around guard");
                info.spin=0;
            }
            if(id==6){
                auto saved=main;
                main.grip=main.aim=motion::basis({-.03365f,-.1575f,-.41f},{0,0,-1},{0,1,0});
                auto through=render();
                check(through.pixels>500 && through.bgra[(H/2)*W+W/2]!=through.bgra[0],"solid scope before lens composition");
                main=saved;
            }
            info.spare=true;
            auto off=f.hand[0].grip;
            f.hand[0].grip=motion::basis({-.265f,-.15f,-.48f},{0,0,-1},{0,1,0});
            auto carried=render(),carriedR=render(1);
            vrLog("Item %d pixels %d -> %d",id,left.pixels,carried.pixels);
            check(carried.bgra!=left.bgra && carriedR.bgra!=right.bgra,"visible offhand ammunition");
            f.hand[0].grip=off;info.spare=false;
            if(id==1||id==3||id==5){
                info.pull=1;
                check(render().bgra!=left.bgra,"moving slide or pump");info.pull=0;
            }
            if(id!=5 && id!=7){
                info.loadPhase=1;
                check(render().bgra!=left.bgra,"removed magazine or swung cylinder");
                if(id==1 || id==3 || id==4){
                    auto empty=render(),emptyRight=render(1);
                    info.drop={main.aim,.075f,.46f,0,id};
                    check(render().bgra!=empty.bgra && render(1).bgra!=emptyRight.bgra,"magazine falls in both eyes");
                    info.drop={};
                }
                info.loadPhase=0;
            }
        }
        vrLog("HL2 %02d PC %d (%d firing) XR %d / %d",id,pc.pixels,shot.pixels,left.pixels,right.pixels);
        vr.add(id-1,render(0,1.f,true));
        if(id<=7) {
            info.reloadProgress=.46f;
            auto reloading=render();
            check(reloading.pixels>150,"XR reload keeps receiver tracked");
            info.reloadProgress=-1;
        }
        if(id==1||id==4||id==5) {
            info.shotAge=.013f;
            auto heated=render(0,1.f,true);
            vr.add(id==1?13:id==4?14:15,heated);
            check(!render(0,.1f).pixels,"shared depth occludes flash");
        }
        check(pc.pixels>150 && pc.bgra!=shot.bgra,"flat mesh and firing animation");
        check(left.pixels>150 && right.pixels>150 && left.bgra!=right.bgra,"stereo projection");
        check(!render(0,.1f).pixels,"shared depth");
    }
    if(argc>1) desktop.save(argv[1]);
    if(argc>2) vr.save(argv[2]);
    info.mainHand=0;
    check(render().pixels>100,"left hand");
    f.hand[0].grip.ok=false;
    check(!render().pixels,"lost tracking");
    info.flat=true;info.terminal=1;
    check(!render().pixels,"terminal");
    info.terminal=0;info.hl2Weapon=0;
    check(!render().pixels,"stock pass");
    vrLog("HL2 WARP passed");
}
