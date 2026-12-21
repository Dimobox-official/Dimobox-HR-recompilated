// Standalone offline D3D11 WARP check. No application, OpenXR runtime or headset.
#include "../src/stereo.hpp"
#include <wrl/client.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using Microsoft::WRL::ComPtr;

void vrLog(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
    std::fputc('\n', stderr);
}

static void check(bool valid, const char* label) {
    if (!valid) { std::fprintf(stderr, "FAILED: %s\n", label); std::exit(1); }
}

// Optional arguments after --radio: source.bgra width height output.bgra
// Both files are tightly packed, top-down. No screenshots ship with the test.
static void radioTest(ID3D11Device* device, ID3D11DeviceContext* ctx, Stereo& stereo,
                      int argc,char** argv) {
    const bool real=argc==6 && std::strcmp(argv[1],"--radio")==0;
    const unsigned w=real?std::atoi(argv[3]):640,h=real?std::atoi(argv[4]):360;
    check(w>=h && h>=320 && w<=8192,"landscape radio source dimensions");
    std::vector<unsigned> pixels(w*h,0xff121211u),depth(w*h,0x00bfffff);
    if(real) {
        auto f=std::fopen(argv[2],"rb");
        check(f && std::fread(pixels.data(),4,w*h,f)==w*h,"read radio capture");
        std::fclose(f);
    }
    const unsigned N=real?1080:360;
    auto texture=[&](unsigned width,unsigned height,DXGI_FORMAT format,UINT flags,unsigned* data) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=width;desc.Height=height;
        desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
        desc.Format=format;
        desc.BindFlags=flags;
        if(!flags){desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;}
        D3D11_SUBRESOURCE_DATA bytes{data,width*4,0};
        ComPtr<ID3D11Texture2D> t;
        check(SUCCEEDED(device->CreateTexture2D(&desc,data?&bytes:nullptr,&t)),"radio texture");
        return t;
    };
    auto z=texture(w,h,DXGI_FORMAT_R24G8_TYPELESS,D3D11_BIND_SHADER_RESOURCE,depth.data());
    D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
    vd.Format=DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    vd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;
    vd.Texture2D.MipLevels=1;
    ComPtr<ID3D11ShaderResourceView> srv;
    check(SUCCEEDED(device->CreateShaderResourceView(z.Get(),&vd,&srv)),"radio depth");
    auto dest=texture(N,N,DXGI_FORMAT_B8G8R8A8_TYPELESS,D3D11_BIND_RENDER_TARGET,nullptr);
    auto staging=texture(N,N,DXGI_FORMAT_B8G8R8A8_UNORM,0,nullptr);
    auto capture=[&] {
        auto source=texture(w,h,DXGI_FORMAT_B8G8R8A8_UNORM,D3D11_BIND_RENDER_TARGET,pixels.data());
        check(stereo.capture(source.Get(),srv.Get()),"radio scene capture");
    };
    auto draw=[&](float side,float roll,bool menu) {
        float a=std::atan(1.f);
        EyeView eye{-a,a,a,-a,side,95.f,roll,menu};
        check(stereo.draw(dest.Get(),DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,eye),"radio eye");
        ctx->CopyResource(staging.Get(),dest.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)),"radio readback");
        std::vector<unsigned> image(N*N);
        for(unsigned y=0;y<N;++y)
            std::memcpy(image.data()+y*N,static_cast<const unsigned char*>(mapped.pData)+y*mapped.RowPitch,N*4);
        ctx->Unmap(staging.Get(),0);
        return image;
    };
    if(real) {
        capture();
        auto image=draw(1.f,0,false);
        auto f=std::fopen(argv[5],"wb");
        check(f && std::fwrite(image.data(),4,N*N,f)==N*N,"write radio eye");
        std::fclose(f);
        return;
    }
    // A red patch inside the source panel should be visible in the inset.
    // Two horizontal cyan lines alone must not trigger the detector.
    const unsigned top=unsigned(h*.08425f),bottom=unsigned(h*.31665f),right=unsigned(w-h*.0707f);
    for(unsigned x=w-h*.54f;x<right;++x) pixels[top*w+x]=pixels[bottom*w+x]=0xff20bdc1u;
    for(unsigned y=h*.14f;y<h*.26f;++y)
        for(unsigned x=w-h*.42f;x<w-h*.30f;++x)pixels[y*w+x]=0xffef1921u;
    const unsigned marker=unsigned(.293f*N)*N+N/2;
    auto red=[&](float side,float roll,bool menu){return int((draw(side,roll,menu)[marker]>>16)&255u);};
    capture();
    check(red(1,0,false)<40,"two cyan lines without side do not trigger radio");
    for(unsigned y=top;y<=bottom;++y)pixels[y*w+right]=0xff17afc0u;
    capture();
    const bool enabled=GetPrivateProfileIntW(L"VR",L"RadioInset",1,L".\\DimoboxVR.ini")!=0;
    check((red(1,.17f,false)>220)==enabled && (red(-1,-.23f,false)>220)==enabled,
          "flat radio survives opposite depth and roll");
    check(red(1,0,true)<40,"radio ignored in menu");
    std::printf("Radio WARP passed. Inset %d, rejected partial frame and menu.\n",enabled);
}

int main(int argc,char** argv) {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    check(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &ctx)), "WARP device");
    Stereo stereo;
    check(stereo.init(device.Get()), "compile and initialize");
    constexpr unsigned W = 256, H = 160;
    std::vector<unsigned> color(W*H), z(W*H, 0x00bfffff); // D24 depth 0.75
    for (unsigned i = 0; i < W*H; ++i) color[i] = 0xff208000u | (i % W);
    auto texture = [&](DXGI_FORMAT format, UINT bind, const unsigned* data = nullptr) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = W; desc.Height = H;
        desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Format = format;
        desc.BindFlags = bind;
        if (!bind) { desc.Usage = D3D11_USAGE_STAGING; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ; }
        D3D11_SUBRESOURCE_DATA bytes{data, W*4, 0};
        ComPtr<ID3D11Texture2D> t;
        check(SUCCEEDED(device->CreateTexture2D(&desc, data ? &bytes : nullptr, &t)), "texture");
        return t;
    };
    auto source = texture(DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_RENDER_TARGET, color.data());
    auto depth = texture(DXGI_FORMAT_R24G8_TYPELESS, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_DEPTH_STENCIL, z.data());
    D3D11_SHADER_RESOURCE_VIEW_DESC vd{};
    vd.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
    vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    vd.Texture2D.MipLevels = 1;
    ComPtr<ID3D11ShaderResourceView> srv;
    check(SUCCEEDED(device->CreateShaderResourceView(depth.Get(), &vd, &srv)), "depth SRV");
    auto dest = texture(DXGI_FORMAT_R8G8B8A8_TYPELESS, D3D11_BIND_RENDER_TARGET);
    auto staging = texture(DXGI_FORMAT_R8G8B8A8_UNORM, 0);
    auto pixel = [&](unsigned x, unsigned y) {
        ctx->CopyResource(staging.Get(), dest.Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        check(SUCCEEDED(ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map)), "read test pixel");
        auto* row = static_cast<unsigned char*>(map.pData) + y * map.RowPitch;
        unsigned value = reinterpret_cast<const unsigned*>(row)[x];
        ctx->Unmap(staging.Get(), 0);
        return value;
    };
    const float h = std::atan(float(H)/W), w = std::atan(1.f);
    EyeView eye{-w, w, h, -h, 1, h*360 / 3.14159265f, 0, false};
    constexpr auto fmt = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    auto draw = [&](float side) {
        eye.shift = side;
        check(stereo.draw(dest.Get(), fmt, eye), "draw");
        return int(pixel(W/2, H/2) & 255);
    };
    D3D11_VIEWPORT sentinel{3,5,111,113,0,1};
    ctx->RSSetViewports(1, &sentinel);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    check(!stereo.draw(dest.Get(), fmt, eye), "reject missing capture");
    check(!stereo.updateFlatLight(),"no flat light without capture");
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=desc.Height=desc.ArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> light;
        check(SUCCEEDED(device->CreateTexture2D(&desc,nullptr,&light)),"light staging");
        auto channel=[&](int index){
            ComPtr<ID3D11Resource> resource;
            stereo.sceneLight()->GetResource(&resource);
            ctx->CopyResource(light.Get(),resource.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            check(SUCCEEDED(ctx->Map(light.Get(),0,D3D11_MAP_READ,0,&mapped)),"read light");
            auto bits=static_cast<unsigned short*>(mapped.pData)[index];
            ctx->Unmap(light.Get(),0);
            return bits; // positive binary16 values sort by their bit patterns
        };
        std::vector<unsigned> pixels(W*H,0xff000000);
        auto dark=texture(DXGI_FORMAT_R8G8B8A8_UNORM,D3D11_BIND_RENDER_TARGET,pixels.data());
        check(stereo.capture(dark.Get(),nullptr) && stereo.updateFlatLight(),"flat dark scene");
        auto low=channel(0);
        check(low<0x3c00 && low>0 && channel(3)==0x3c00,"darkening, valid alpha");
        check(stereo.updateFlatLight() && channel(0)==low,"no second adaptation in same frame");
        std::fill(pixels.begin(),pixels.end(),0xff0000ff);
        auto warm=texture(DXGI_FORMAT_R8G8B8A8_UNORM,D3D11_BIND_RENDER_TARGET,pixels.data());
        check(stereo.capture(warm.Get(),nullptr) && stereo.updateFlatLight(),"warm flat scene");
        check(channel(0)>channel(2),"warm tint on PC");
        unsigned red=channel(0);
        check(stereo.capture(warm.Get(),nullptr),"warm VR capture");
        draw(1);check(channel(0)>red,"VR adaptation");
        red=channel(0);draw(-1);check(channel(0)==red,"both eyes share light");
        std::puts("Scene lighting WARP passed for dark and red PC frames, both VR eyes");
    }
    check(stereo.capture(source.Get(), nullptr), "mono capture");
    int mono = draw(1);
    check(mono == draw(-1) && std::abs(mono - 128) <= 1, "mono and sRGB round trip");
    // Mirror must include the final overlay pixels, with no second gamma pass.
    auto finish=texture(fmt,D3D11_BIND_RENDER_TARGET,color.data());
    check(!stereo.mirrorEye(finish.Get(),fmt),"mirror opt out");
    stereo.mirrorTarget(dest.Get());
    check(stereo.mirrorEye(finish.Get(),fmt),"mirror final image");
    check(std::abs(int(pixel(W/2,H/2)&255)-128)<=1,"mirror gamma");
    stereo.mirrorTarget(dest.Get(),true);
    std::vector<unsigned> rightRGB(W*H,0xff22e022u);
    auto testRight=texture(fmt,D3D11_BIND_RENDER_TARGET,rightRGB.data());
    check(stereo.mirrorEye(finish.Get(),fmt,0) && stereo.mirrorEye(testRight.Get(),fmt,1),"dual capture");
    check(std::abs(int(pixel(W/4,H/2)&255)-128)<3 && ((pixel(W*3/4,H/2)>>8)&255)==224,"OBS left and right preserved");
    stereo.mirrorTarget(nullptr);
    check(stereo.capture(source.Get(), srv.Get()), "stereo capture");
    int left = draw(1), right = draw(-1);
    check(left < mono && right > mono && std::abs((right-left) - 20.352f) < 2, "calibrated stereo disparity");
    for (int i=0;i<4;i++) {
        check(stereo.capture(source.Get(),nullptr) && !stereo.hasDepth() && draw(1)==mono,
              "drop stale disparity immediately");
        check(stereo.capture(source.Get(),srv.Get()) && !stereo.hasDepth() && draw(1)==mono,
              "alternating depth does not flash");
    }
    check(stereo.capture(source.Get(),srv.Get()) && !stereo.hasDepth(),"wait for stable depth");
    int last=mono;
    for (int i=0;i<4;i++) {
        check(stereo.capture(source.Get(),srv.Get()) && stereo.hasDepth(),"restore fresh depth");
        int next=draw(1);
        check(next<last && next>=left,"increasing separation");
        last=next;
    }
    check(last==left,"full separation restored");
    eye.menu = true;
    check(draw(1) == draw(-1) && pixel(5, H/2) == 0xff000000, "menu plane");
    eye.cursorX = 0.5f;
    eye.cursorY = 0.5f + 0.5f/(H*0.8f); // horizontal ring through the sampled row center
    draw(1);
    check(((pixel(129, 80) >> 8) & 255) > 160, "menu pointer");
    eye.cursorX = -1;
    eye.hands[0][0]=1.f/W; eye.hands[0][1]=-1.f/W;
    eye.hands[0][2]=.04f; eye.hands[0][3]=.8f;
    draw(1);
    check(((pixel(W/2,H/2)>>16)&255)>210, "left Touch marker");
    eye.hands[0][2]=0;
    eye.hands[1][0]=1.f/W; eye.hands[1][1]=-1.f/W;
    eye.hands[1][2]=.04f; eye.hands[1][3]=.8f;
    check(draw(1)>210,"right Touch marker");
    eye.hands[1][2]=0;
    // Per-pixel XY ramp for the front page. The central pixel is exactly on
    // the eye axis with this slightly asymmetric test frustum.
    for(unsigned i=0;i<W*H;i++)color[i]=0xff200000u | ((i/W)<<8) | (i%W);
    auto menuSource=texture(DXGI_FORMAT_R8G8B8A8_UNORM,D3D11_BIND_RENDER_TARGET,color.data());
    check(stereo.capture(menuSource.Get(),srv.Get()),"menu capture");
    eye.left=std::atan(-1.f-1.f/W);eye.right=std::atan(1.f-1.f/W);
    eye.up=std::atan(float(H+1)/W);eye.down=std::atan((1.f-H)/W);
    tracking::MenuPlane panel;
    VrPose center;
    center.ok=true; center.p[1]=1.72f;
    panel.update(true,false,center);
    auto panelPixel=[&](VrPose view) {
        eye.panel=panel.forEye(view);
        draw(1);
        return pixel(W/2,H/2);
    };
    auto matchesPointer=[&](VrPose view) {
        float u=0,v=0;
        check(tracking::project(tracking::pointerRay(panel.anchor,view,true,0),
                                float(W)/H,95,true,u,v),"controller intersects panel");
        auto p=panelPixel(view);
        check(std::abs(float(p&255)+.5f-u*W)<1.5f &&
              std::abs(float((p>>8)&255)+.5f-v*H)<1.5f,"controller ray and eye projection agree");
    };
    VrPose lEye=center,rEye=center;
    lEye.p[0]=-.032f;rEye.p[0]=.032f;
    int a=panelPixel(lEye)&255,b=panelPixel(rEye)&255;
    check(std::abs((b-a)-6.4f)<1.5f,"menu parallax for 64 mm IPD");
    matchesPointer(lEye);matchesPointer(rEye);
    VrPose turn=center;
    turn.q[1]=-std::sin(.19f);turn.q[3]=std::cos(.19f);
    panel.update(true,false,turn);
    check((panelPixel(turn)&255)>185,"yaw moves the panel left");
    matchesPointer(turn);
    turn.p[0]+=.108f;turn.p[1]+=.06f;turn.p[2]-=.12f;
    matchesPointer(turn);
    VrPose pitch=center;
    pitch.q[0]=std::sin(.13f);pitch.q[3]=std::cos(.13f);
    check(((panelPixel(pitch)>>8)&255)<42,"pitch reveals the top of the panel");
    matchesPointer(pitch);
    VrPose roll=center;
    roll.q[2]=roll.q[3]=std::sqrt(.5f);
    panelPixel(roll);
    check(std::abs(int(pixel(W/2,H/4)&255)-78)<=2,"roll keeps menu fixed");
    VrPose away=center;away.q[1]=1;away.q[3]=0;
    check(panelPixel(away)==0xff000000,"panel behind the user is not mirrored");
    panel.update(true,true,away);
    check(std::abs(int(panelPixel(away)&255)-128)<=1,"recenter moved panel into view");
    matchesPointer(away);
    panel.update(false,false,away);
    check(!panel.forEye(away).active,"exit clears menu reference");
    eye.panel={};
    eye.up=h;eye.down=-h;
    eye.menu = false;
    eye.left = std::atan(-0.5f); eye.right = std::atan(1.5f);
    check(std::abs(draw(0) - 192) <= 1, "asymmetric frustum");
    eye.roll = 1.57079633f;
    check(std::abs(draw(0) - 128) <= 1, "roll");
    // Sample a central crop with 920 pixels per tangent unit, like the
    // Quest runtime at 1840 vertical pixels per eye. No actual HMD required.
    auto crop = [&](float pixel, float vfov) {
        eye = {std::atan((-.5f*W-.5f)*pixel),std::atan((W*.5f-.5f)*pixel),
               std::atan((H*.5f+.5f)*pixel),std::atan((.5f-H*.5f)*pixel),0,vfov,0,false};
    };
    for(unsigned i=0;i<W*H;i++)color[i]=(i%W<W/2)?0xff303030:0xffc0c0c0;
    auto edgeSource=texture(DXGI_FORMAT_R8G8B8A8_UNORM,D3D11_BIND_RENDER_TARGET,color.data());
    check(stereo.capture(edgeSource.Get(),nullptr),"magnified scene");
    crop(.5f/H,90);
    draw(0);
    auto green=[&](int dx){return int((pixel(W/2+dx,H/2)>>8)&255);};
    int dark=green(-1),bright=green(1);
    check(green(-6)==48 && green(6)==192 && green(-3)>=47 && green(3)<=193,
          "flat colors unchanged and edge bounded");
    const int sharpness=int(GetPrivateProfileIntW(L"VR",L"Sharpness",40,L".\\DimoboxVR.ini"));
    if(sharpness>=40) check(dark<109 && bright>170,"magnified details exceed bilinear contrast");
    if(sharpness<=0) check(std::abs(dark-109)<3 && std::abs(bright-170)<3,"linear fallback");

    for(float fov:{75.f,95.f,110.f}) {
        crop(1.f/920,fov);
        eye.cursorX=eye.cursorY=.5f;

        draw(0);
        check(green(4)<200 && green(8)<200,"gameplay has no screen reticle");
    }
    crop(1.f/920,95);
    VrPose palm=center;palm.p[1]-=.1391f;palm.p[2]=-.43f;
    eye.setSight(center,palm,palm,3,true);draw(0);
    check((pixel(W/2,H/2)&255)>235 && green(0)<85,"aligned SMG reflex");
    palm.p[0]+=.05f;eye.setSight(center,palm,palm,3,true);draw(0);
    check((pixel(W/2,H/2)&255)<205,"eye outside reflex");
    palm=center;palm.p[1]-=.1575f;palm.p[2]=-.43f;
    eye.setSight(center,palm,palm,6,true);draw(0);
    check((pixel(W/2,H/2)&255)>235 && green(12)<60,"crossbow reticle");
    check(stereo.capture(source.Get(),nullptr),"scope gradient");
    crop(.003f,90);draw(0);
    int unzoomed=pixel(W/2+30,H/2+16)&255;
    eye.setSight(center,palm,palm,6,true);draw(0);
    int magnified=pixel(W/2+30,H/2+16)&255;
    check(unzoomed>=134 && magnified>=128 && std::abs((unzoomed-128)-3*(magnified-128))<=3,"scope 3x");
    // Simulate the hand and bolt covering the whole target after scene pass.
    ComPtr<ID3D11RenderTargetView> overlayCheck;
    D3D11_RENDER_TARGET_VIEW_DESC lensRT{};
    lensRT.Format=fmt;lensRT.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
    check(SUCCEEDED(device->CreateRenderTargetView(dest.Get(),&lensRT,&overlayCheck)),"lens test target");
    const float cover[]={0,1,0,1};
    ctx->ClearRenderTargetView(overlayCheck.Get(),cover);
    eye.glassPass=true;draw(0);
    std::printf("Lens centre R=%d G=%d, outside G=%d\n",pixel(W/2,H/2)&255,green(0),green(88));
    check((pixel(W/2,H/2)&255)>220 && green(0)<95 && green(88)>245,"lens over hands, stock preserved");
    eye.opticView(4,{0,0,-.2f},{0,0,-1},{1,0,0},.06f);
    eye.glassPass=true;draw(0);
    auto thermalPixel=pixel(W/2+21,H/2+8);
    eye.opticView(3,{0,0,-.2f},{0,0,-1},{1,0,0},.06f);draw(0);
    check(pixel(W/2+21,H/2+8)!=thermalPixel,"thermal and 3x optics differ");
    eye.glassPass=false;eye.sight[0][3]=0;
    check(stereo.capture(edgeSource.Get(),nullptr),"death scene");
    eye={-h,h,h,-h,0,95.f,0,true};
    panel.update(true,true,center);
    eye.deathView=true;eye.panel=panel.forEye(center);draw(0);
    check(green(20)>170,"death view scene");
    eye.panel=panel.forEye(away);draw(0);
    check(green(20)<10,"death view follows head rotation");
    auto* overlay=stereo.spawnSurface();
    check(overlay!=nullptr,"separate spawn texture");
    ComPtr<ID3D11RenderTargetView> overlayTarget;
    check(SUCCEEDED(device->CreateRenderTargetView(overlay,nullptr,&overlayTarget)),"spawn surface RTV");
    constexpr float clear[4]{};
    ctx->ClearRenderTargetView(overlayTarget.Get(),clear);
    check(stereo.capture(source.Get(),srv.Get()),"scene behind spawn panel");
    eye={-h,h,h,-h,0,95.f,0,false};
    draw(0);
    unsigned background=pixel(W/2,H/2);
    panel.update(true,true,center);
    eye.spawn=true;eye.panel=panel.forEye(center);
    draw(0);
    check(pixel(W/2,H/2)==background,"transparent spawn surface preserves the scene");
    constexpr float opaqueRed[4]={1,0,0,1};
    ctx->ClearRenderTargetView(overlayTarget.Get(),opaqueRed);
    draw(0);
    check((pixel(W/2,H/2)&0xffffff)==255,"spawn surface composites over the game");
    eye.spawn=false;eye.menu=eye.cinema=true;
    panel.update(true,true,center,true);
    eye.panel=panel.forEye(center);
    check(eye.panel.active && panel.distance()==2.4f,"cinema locked at 2.4 metres");
    draw(0);
    check((pixel(W/2,H/2)&255)>105,"film screen appears in front of user");
    std::printf("Cinema, spawn overlay, hidden screen reticle and depth recovery passed. Magnified edge %d..%d.\n",dark,bright);
    D3D11_VIEWPORT after{};
    UINT count = 1;
    ctx->RSGetViewports(&count, &after);
    D3D11_PRIMITIVE_TOPOLOGY topology;
    ctx->IAGetPrimitiveTopology(&topology);
    check(count == 1 && after.Width == sentinel.Width && after.TopLeftX == sentinel.TopLeftX &&
        topology == D3D11_PRIMITIVE_TOPOLOGY_LINELIST, "host state restoration");
    radioTest(device.Get(),ctx.Get(),stereo,argc,argv);
    check(!stereo.capture(nullptr, srv.Get()) && !stereo.draw(dest.Get(), fmt, eye), "discard stale capture");
    stereo.shutdown();
    check(!stereo.capture(source.Get(), nullptr), "shutdown");
    std::printf("Stereo WARP passed. Left %d, mono %d, right %d, disparity %d px. Tracked panel disparity %d px, yaw, pitch, roll, pointer and recenter OK\n",left,mono,right,right-left,b-a);
}
