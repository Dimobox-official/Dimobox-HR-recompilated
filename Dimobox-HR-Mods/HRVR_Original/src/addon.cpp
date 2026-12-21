// Dimobox original-game VR. The isolated ReShade profile loads this add-on.
#include "controls.hpp"
#include <reshade.hpp>
#include <wrl/client.h>
#include <cstdio>
#include <cstdarg>
#include <memory>
#include <cstring>

void vrLog(const char *fmt,...) {
    char text[1024]{};
    va_list args;
    va_start(args,fmt);
    vsnprintf(text,sizeof text,fmt,args);
    va_end(args);
    reshade::log::message(reshade::log::level::info,text);
    if(auto file=fopen("DimoboxVR.log","a")) {
        fprintf(file,"%llu  %s\n",(unsigned long long)GetTickCount64(),text);
        fclose(file);
    }
}
namespace {
using Microsoft::WRL::ComPtr;
using Runtime=reshade::api::effect_runtime;
extern "C" uint64_t reduxBackBuffer(Runtime *);
extern "C" uint64_t reduxDepth(Runtime *);
struct Bridge {
    Runtime* owner{};
    ID3D11Device* device{};
    Stereo renderer;
    Gloves gloves;
    bool mod=false,flat=false;
    int mirror=1;
    bool showGloves=false, demo=false, toggle=false;
    ULONGLONG started=0;
    Controls controls;
    Headset headset;
    ComPtr<ID3D11Texture2D> half;
    int depth=-1;
    unsigned frames=0;
    bool xr=false, preview=false, previous=false, succeeded=false, failed=false;

    ULONGLONG retryAt=0,unfocusedSince=0;
    unsigned retries=0;
    int inputMask=-1;
    bool retryKey=false;
    bool awaitingWake=true;
    // On wake the VR monitor sometimes owns the foreground. Make a single
    // request only for a VR status window, never take focus from other apps.
    static bool restoreFromMonitor(HWND game) {
        HWND front=GetForegroundWindow();
        DWORD pid=0;
        if(!front || !GetWindowThreadProcessId(front,&pid) || !pid)return false;
        HANDLE proc=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
        if(!proc)return false;
        wchar_t path[1024]{};
        DWORD size=_countof(path);
        bool read=QueryFullProcessImageNameW(proc,0,path,&size)!=0;
        CloseHandle(proc);
        if(!read)return false;
        auto name=wcsrchr(path,L'\\');
        if(!name || (_wcsicmp(name+1,L"vrmonitor.exe") && _wcsicmp(name+1,L"OculusDash.exe")))return false;
        if(GetForegroundWindow()!=front)return false;
        SetForegroundWindow(game);
        return GetForegroundWindow()==game;
    }
    void disconnect(bool quit) {
        controls.suspend();
        headset.shutdown();
        xr=succeeded=false;
        inputMask=-1;
        unfocusedSince=0;
        // A user exit should not immediately reopen the headset.
        if(quit) {
            retryAt=~ULONGLONG(0);
            vrLog("XR exited by runtime. F7 in the game to reconnect.");
            return;
        }
        unsigned delay=retries<3?3500:retries<6?10000:30000;
        retries++;
        retryAt=GetTickCount64()+delay;
        vrLog("XR disconnected. Retrying in %u ms, or press F7 in Redux.",delay);
    }
    bool connect() {
        xr=headset.init(device,controls.settings.scale);
        if(!xr)disconnect(false);
        else vrLog("OpenXR session created, waiting for focus");
        return xr;
    }
    bool start(Runtime *rt,bool emulate) {
        owner=rt;
        preview=emulate;
        device=reinterpret_cast<ID3D11Device*>(rt->get_device()->get_native());
        controls.settings.load();
        controls.motion.manual=controls.settings.manualReload;
        mirror=GetPrivateProfileIntW(L"VR",L"MirrorEye",1,L".\\DimoboxVR.ini");
        controls.motion.eyeCm=std::clamp(int(GetPrivateProfileIntW(L"VR",L"EyeHeightCm",185,L".\\DimoboxVR.ini")),140,205);
        mod=mods::enabled();flat=mod && !preview && GetEnvironmentVariableW(L"DIMOBOX_MOD_FLAT",nullptr,0)>0;
        vrLog("Dimobox Redux 0.6.16  D3D11  mode=%s",flat?"Mods PC":preview?"SBS preview":"OpenXR");
        if(!flat) vrLog("VR standing eyes=%d cm, vertical FOV=%.1f",
                         controls.motion.eyeCm,controls.settings.vfov);
        if(!device || !renderer.init(device)) return false;
        started=GetTickCount64();
        showGloves=(flat || controls.settings.gloves) && gloves.init(device,".",flat);
        if(mod)controls.startMods(device,flat,showGloves && gloves.hasHl2(),showGloves && gloves.hasPhysgun());
        controls.motion.overlay=showGloves && gloves.hasKatana();
        controls.motion.gunOverlay=showGloves && gloves.hasFirearms();
        if(!showGloves) vrLog("Gloves disabled, using tracking markers");
        if(!preview && !flat)connect();
        return true;
    }
    void stop() {
        controls.suspend();
        headset.shutdown();
        half.Reset();
        gloves.shutdown();
        renderer.shutdown();
        vrLog("Bridge closed after %u frames",frames);
    }
    // Test poses only. Never send a simulated action to the original game.
    bool previewHands(ID3D11Texture2D* dest, DXGI_FORMAT fmt, const EyeView& eye, int i,float t) {
        VrFrame f;
        f.head.ok=f.eye[i].ok=true;
        f.eye[i].p[0]=i?.032f:-.032f;
        f.fov[i][0]=eye.left; f.fov[i][1]=eye.right;
        f.fov[i][2]=eye.up; f.fov[i][3]=eye.down;
        for(int h=0;h<2;++h) {
            float s=h?1.f:-1.f;
            auto& hand=f.hand[h];
            hand.grip=VrPose{{s*.135f,-.046f+.017f*std::sin(t*3+s),-.275f},
                             {s*.70710678f,0,.70710678f,0},true};
            hand.squeeze=std::clamp(2.f*std::sin(t*1.570796f+s),0.f,1.f);
            hand.trigger=std::clamp(2.f*std::sin(t*.785398f+s),0.f,1.f);
            hand.idxTouch=hand.trigger>.1f;
            hand.thumbTouch=hand.squeeze>.5f;
        }
        GloveInfo info;
        info.english=controls.settings.english;
        info.health=78;info.armor=94;info.ammo=250;
        info.skillPoints=3;info.hudTimeMs=1+uint64_t(t*1000);
        if(t<3.f) {
            info.achievementIndex=19518898;
            info.achievementAge=t;
        } else if(t>=16.f) {
            info.terminal=t<18.f?1:2;
            return gloves.draw(dest,fmt,f,i,info);
        }
        info.ammoFraction=.65f;info.xpFraction=.44f;
        if(t>=12.f && gloves.hasKatana()) {
            using motion::operator-;
            using motion::operator*;
            info.slot=3;info.drawBlade=true;info.twoHand=true;
            auto axis=motion::unit({-.85f,.42f+.18f*std::sin(t*3.f),-.2f});
            tracking::Vec palm{.29f,-.175f,-.43f};
            f.hand[1].grip=motion::basis(palm,axis,{0,0,1});
            palm=palm-axis*.115f;
            f.hand[0].grip=motion::basis(palm,axis,{0,0,1});
        } else if(t>=7.f && gloves.hasFirearms()) {
            info.drawGun=info.twoHand=true;
            info.slot=t<9.5f?1:2;
            info.modeCurrent=1+int((t-7.f)*2)%5;
            info.shotAge=std::fmod(t,.5f);
            f.hand[1].grip.p[0]=.17f;f.hand[1].grip.p[1]=-.134f;f.hand[1].grip.p[2]=-.34f;
            motion::Motion sample;
            sample.info=info;
            auto& h=sample.hands[1];
            h.valid=true;
            h.dir=motion::unit({-.71f,.06f*std::sin(t*4.f),-.64f});
            h.up={0,1,0};
            sample.fitToGun(f);
        } else if(t>=3.f) {
            f.hand[1].aim=VrPose{{.066f,-.076f,-.264f},{0,0,0,1},true};
            info.wheel=true; info.slot=t<5.f?1:2;
            info.modeMask=31;info.modeCurrent=1;
            info.modeSelected=1+int((t-3.f)*2)%5;
        }
        return gloves.draw(dest,fmt,f,i,info);
    }
    // Side-by-side preview exercises the same capture and renderer without an XR runtime.
    bool monitor(ID3D11Texture2D *source,const D3D11_TEXTURE2D_DESC& src,float aspect) {
        if(src.Width<2) return false;
        DXGI_FORMAT fmt;
        switch(src.Format) {
            case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            case DXGI_FORMAT_B8G8R8A8_TYPELESS: fmt=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;break;
            default: fmt=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;break;
        }
        if(!half) {
            D3D11_TEXTURE2D_DESC t{};
            t.Width=src.Width/2;t.Height=src.Height;
            t.ArraySize=t.MipLevels=t.SampleDesc.Count=1;
            t.Format=fmt;
            t.BindFlags=D3D11_BIND_RENDER_TARGET;
            if(FAILED(device->CreateTexture2D(&t,nullptr,&half))) return false;
        }
        ComPtr<ID3D11DeviceContext> ctx;
        device->GetImmediateContext(&ctx);
        float vfov=controls.settings.vfov;
        float v=vfov/(tracking::deg*2);
        // Keep the game proportions, letterbox when necessary.
        float h=std::atan(std::tan(v)*aspect);
        float y=std::atan(std::tan(v)*2);
        float demoTime=float((GetTickCount64()-started)%20000)*.001f;
        for(int i=0;i<2;++i) {
            EyeView eye{-h,h,y,-y,(i?-1.f:1.f)*controls.settings.separation,vfov,0,false};
            if(!renderer.draw(half.Get(),fmt,eye)) return false;
            if(demo && showGloves && !previewHands(half.Get(),fmt,eye,i,demoTime)) return false;
            ctx->CopySubresourceRegion(source,0,i*(src.Width/2),0,0,half.Get(),0,nullptr);
        }
        return true;
    }
    bool capture(ID3D11Texture2D *source, const D3D11_TEXTURE2D_DESC& desc) {
        auto z=reinterpret_cast<ID3D11ShaderResourceView*>(reduxDepth(owner));
        if(!renderer.capture(source,z)) return false;
        int now=renderer.hasDepth();
        if(depth!=now) {
            depth=now;
            vrLog("Frame %ux%u DXGI %d depth=%s",desc.Width,desc.Height,int(desc.Format),now?"valid":"unavailable (mono)");
        }
        return true;
    }
    void present() {
        if(failed) return;
        ++frames;
        auto hwnd=static_cast<HWND>(owner->get_hwnd());
        auto color=reinterpret_cast<ID3D11Texture2D*>(reduxBackBuffer(owner));
        if(!color) return;
        D3D11_TEXTURE2D_DESC desc{};
        color->GetDesc(&desc);
        if(!desc.Width || !desc.Height) return;
        float aspect=float(desc.Width)/float(desc.Height);
        bool here=hwnd && GetForegroundWindow()==hwnd && !IsIconic(hwnd);
        if(flat) {
            controls.stepFlat(here,headset.actions,owner);
            auto info=controls.motion.info;
            if(here && (info.hl2Weapon || info.sandboxTool) && showGloves){
                VrFrame f;
                f.head.ok=f.eye[0].ok=true;
                float t=std::max(std::tan(44.f*.008726646f),.56f/aspect);
                f.fov[0][1]=std::atan(t*aspect);f.fov[0][0]=-f.fov[0][1];
                f.fov[0][2]=std::atan(t);f.fov[0][3]=-f.fov[0][2];
                auto fmt=desc.Format;
                if(fmt==DXGI_FORMAT_R8G8B8A8_TYPELESS)fmt=DXGI_FORMAT_R8G8B8A8_UNORM;
                if(fmt==DXGI_FORMAT_B8G8R8A8_TYPELESS)fmt=DXGI_FORMAT_B8G8R8A8_UNORM;
                const bool captured=renderer.capture(color,nullptr);
                info.sceneLight=captured && renderer.updateFlatLight()?renderer.sceneLight():nullptr;
                const bool ads=captured && iw5::valid(info.selectedId) && info.zoom && info.optic &&
                    info.reloadProgress<0 && info.sprint<.2f;
                if(!gloves.draw(color,fmt,f,0,info)) {
                    vrLog("Flat weapon render failed, disabling arsenal");
                    controls.options.hl2=controls.options.assetsHL2=false;
                } else if(!succeeded){
                    succeeded=true;vrLog("First flat viewmodel rendered");
                }
                if(ads){
                    EyeView lens{};
                    lens.left=f.fov[0][0];lens.right=f.fov[0][1];lens.up=f.fov[0][2];lens.down=f.fov[0][3];
                    lens.vfov=lens.up*2*tracking::deg;lens.glassPass=true;
                    lens.opticView(info.optic,{0,0,-.256f},{0,0,-1},{1,0,0},info.optic>=3?.076f:.037f);
                    renderer.draw(color,fmt,lens);
                }
            }
            controls.drawMods(owner,color,hwnd);
            return;
        }
        if(preview) {
            bool handKey=here && (GetAsyncKeyState(VK_F10)&0x8000);
            if(handKey && !toggle) demo=!demo;
            toggle=handKey;
            bool key=here && (GetAsyncKeyState(VK_F9)&0x8000);
            if(key && !previous) controls.mode=1-controls.mode;
            previous=key;
            if(controls.mode) return;
            if(!capture(color,desc) || !monitor(color,desc,aspect)) {
                failed=true;
                vrLog("SBS rendering failed");
            } else if(!succeeded) {
                succeeded=true;
                vrLog("SBS first pair rendered");
                if(demo && showGloves) vrLog("Both gloves rendered in preview: %s",gloves.hasHero()?"Fletcher":"procedural fallback");
            }
            return;
        }
        bool key=here && (GetAsyncKeyState(VK_F7)&0x8000);
        bool manual=key && !retryKey;
        retryKey=key;
        if(manual && xr)disconnect(false);
        if(!xr) {
            if(!manual && (GetTickCount64()<retryAt || IsIconic(hwnd)))return;
            if(!connect())return;
        }
        VrFrame f;
        if(!headset.begin(f)) {
            awaitingWake=true;
            if(headset.ended())disconnect(headset.exiting());
            else controls.suspend();
            return;
        }
        if(!headset.focused())awaitingWake=true;
        if((awaitingWake || headset.recentered) && headset.focused() && f.render){
            headset.recentered=false;
            controls.suspend();
            vrLog("OpenXR tracking resumed. Reset anchor and Touch edges");
            awaitingWake=false;
            if(!here && !IsIconic(hwnd))here=restoreFromMonitor(hwnd);
        }
        const auto input=tracking::InputFocus::frame(headset.focused(),f.render,here);
        const int mask=(headset.focused()?1:0)|(here?2:0)|(f.render?4:0)|
            (f.hand[0].grip.ok?8:0)|(f.hand[1].grip.ok?16:0);
        if(inputMask!=mask) {
            inputMask=mask;
            vrLog("XR focus=%d game window=%d render=%d hands=%d/%d",
                  int(headset.focused()),int(here),int(f.render),int(f.hand[0].grip.ok),int(f.hand[1].grip.ok));
        }
        if(headset.focused()){
            retries=0;
            unfocusedSince=0;
        } else if(!unfocusedSince)unfocusedSince=GetTickCount64();
        else if(unfocusedSince!=~ULONGLONG(0) && GetTickCount64()-unfocusedSince>6500){
            vrLog("OpenXR has no input focus. Close headset dashboard or desktop theatre.");
            unfocusedSince=~ULONGLONG(0);
        }
        auto* spawnSurface=mod && f.render ? renderer.spawnSurface() : nullptr;
        if(mod && f.render)controls.drawMods(owner,color,hwnd,spawnSurface);
        if(!f.render || !capture(color,desc)) {
            controls.suspend();
            headset.end();
            return;
        }
        EyeView eyes[2]{};
        eyes[0].menu=true;
        if(input.tracked) controls.step(hwnd,f,headset.actions,aspect,eyes[0],spawnSurface!=nullptr,input.desktop);
        else controls.suspend();
        eyes[1]=eyes[0];
        float sep=tracking::separation(f)*controls.settings.separation;
        for(int i=0;i<2;++i) {
            auto& e=eyes[i];
            e.shift=i?-sep:sep;
            if(e.menu || e.spawn) e.panel=controls.mainScreen.forEye(f.eye[i]);
            e.vfov=controls.settings.vfov;
            e.left=f.fov[i][0];e.right=f.fov[i][1];e.up=f.fov[i][2];e.down=f.fov[i][3];
            if(input.tracked && !showGloves && controls.settings.markers)
                for(int h=0;h<2;++h) tracking::marker(f.eye[i],f.hand[h],e.hands[h]);
        }
        GloveInfo display=controls.motion.info;
        if(eyes[0].menu || eyes[0].spawn || controls.driving()) display=GloveInfo{};
        else if(display.terminal) {
            // Restore free hand poses so the gun cannot obscure the terminal.
            display.drawGun=display.drawBlade=display.twoHand=display.wheel=display.arsenal=false;
            display.hl2Weapon=0;
            auto& hand=f.hand[1];
            if(hand.grip.ok && hand.aim.ok){
                using namespace motion;
                display.pointingHand=1;
                auto d=rotate(hand.aim,{0,0,-1});
                auto up=rotate(hand.aim,{0,1,0});
                auto side=rotate(hand.aim,{1,0,0});
                auto anchor=xyz(hand.grip);
                hand.grip=basis(anchor,up,d*(-1.f));
                display.menuBeamStart=anchor+d*.127f+up*.022f+side*.012f;
                display.menuBeamEnd=display.menuBeamStart+d*1.35f;
            }
        }
        else {
            controls.motion.fitToHandle(f);
            controls.motion.fitToGun(f);
            const auto& g=f.hand[display.mainHand];
            if(showGloves && display.drawGun && !display.wheel && !display.arsenal && iw5::valid(display.selectedId)){
                int kind=display.optic;
                if(kind && g.aim.ok && g.grip.ok)for(int i=0;i<2;++i){
                    auto view=[&](tracking::Vec v){return tracking::rotate(f.eye[i],tracking::rotate(g.aim,v),true);};
                    auto pos=tracking::relativePosition(f.eye[i],g.grip);
                    auto local=lensPosition(display.hl2Weapon,display.selectedId,kind);
                    if(!display.mainHand)local.x=-local.x;
                    float radius[]={0,.0125f,.0145f,.014f,.0117f};
                    eyes[i].opticView(kind,motion::operator+(pos,view(local)),view({0,0,-1}),view({1,0,0}),radius[kind]);
                }
            }else if(showGloves && display.drawGun && !display.wheel && !display.arsenal &&
               manualRig(display.hl2Weapon) && (display.hl2Weapon==6 || display.hl2Weapon==3)){
                for(int i=0;i<2;++i)eyes[i].setSight(f.eye[i],g.grip,g.aim,display.hl2Weapon,display.mainHand==1);
            }
        }
        if((eyes[0].spawn || (eyes[0].menu && !eyes[0].cinema)) && eyes[0].cursorX>=0 &&
           controls.mainScreen.anchor.ok){
            const auto& aim=f.hand[eyes[0].spawn?1:controls.menuHand].aim;
            const auto& anchor=controls.mainScreen.anchor;
            if(aim.ok){
                auto point=tracking::rotate(anchor,tracking::pointerRay(anchor,aim,true,0,controls.mainScreen.distance()));
                display.menuBeamStart={aim.p[0],aim.p[1],aim.p[2]};
                const int index=eyes[0].spawn?1:controls.menuHand;
                auto& grip=f.hand[index].grip;
                if(grip.ok){
                    using namespace motion;
                    display.pointingHand=index;
                    auto end=xyz(anchor)+point;
                    auto dir=unit(end-xyz(grip));
                    auto palmUp=rotate(aim,{0,1,0});
                    grip=basis(xyz(grip),palmUp,dir*(-1.f));
                    display.menuBeamStart=xyz(grip)+dir*.136f;
                }
                display.menuBeamEnd={point.x+anchor.p[0],point.y+anchor.p[1],point.z+anchor.p[2]};
            }
        }
        if(!eyes[0].menu && !eyes[0].spawn)display.sceneLight=renderer.sceneLight();
        display.english=controls.settings.english;
        display.hudTimeMs=GetTickCount64();
        renderer.mirrorTarget(mirror && input.tracked ? color : nullptr,mirror==1);
        headset.end(&renderer,eyes,showGloves && input.tracked && !eyes[0].cinema?&gloves:nullptr,&f,&display);
        renderer.mirrorTarget(nullptr);
        if(!succeeded && !headset.ended()) {
            vrLog("First XR projection submitted");
            succeeded=true;
        }
    }
};
std::unique_ptr<Bridge> bridge;
bool preview=false, enabled=false, handDemo=false;
// The launcher may request a single video restart from autoexec. Don't
// create an OpenXR session for the temporary, pre-autoexec swapchain.
bool waitingForRestart=false;
Runtime* startupRuntime=nullptr;
ULONGLONG startupDeadline=0;
void onFrame(Runtime *rt) {
    if(!enabled || rt->get_device()->get_api()!=reshade::api::device_api::d3d11 || !rt->get_hwnd()) return;
    if(waitingForRestart) {
        if(!startupRuntime) {
            startupRuntime=rt;
            startupDeadline=GetTickCount64()+10000;
            vrLog("Waiting for Redux scene resolution");
        }
        if(GetTickCount64()<startupDeadline)return;
        waitingForRestart=false;
        startupRuntime=nullptr;
        vrLog("No video restart observed, using current resolution");
    }
    if(!bridge) {
        bridge=std::make_unique<Bridge>();
        bridge->demo=handDemo;
        bridge->failed=!bridge->start(rt,preview);
    }
    if(bridge->owner==rt) bridge->present();
}
void onDestroy(Runtime *rt) {
    if(rt==startupRuntime) {
        waitingForRestart=false;
        startupRuntime=nullptr;
    }
    if(bridge && bridge->owner==rt) {
        bridge->stop();
        bridge.reset();
    }
}
}
extern "C" {
__declspec(dllexport) const char *NAME="Dimobox HR Redux VR";
__declspec(dllexport) const char *DESCRIPTION="Original x64 OpenXR and stereoscopic preview";
__declspec(dllexport) bool AddonInit(HMODULE self,HMODULE host) {
    if(!reshade::register_addon(self,host)) return false;
    char mode[32]{};
    GetEnvironmentVariableA("DIMObox_HRVR",mode,sizeof mode);
    handDemo=std::strcmp(mode,"hands")==0;
    preview=handDemo || std::strcmp(mode,"preview")==0;
    enabled=preview || std::strcmp(mode,"openxr")==0 || (mods::enabled() && std::strcmp(mode,"mods")==0);
    waitingForRestart=GetEnvironmentVariableW(L"DIMOBOX_VR_RESTART",nullptr,0)>0;
    if(enabled) {
        if(auto log=fopen("DimoboxVR.log","w")) fclose(log);
        vrLog("ReShade callback registered");
        reshade::register_event<reshade::addon_event::reshade_present>(onFrame);
        reshade::register_event<reshade::addon_event::destroy_effect_runtime>(onDestroy);
    }
    return true;
}
__declspec(dllexport) void AddonUninit(HMODULE self,HMODULE host) {
    if(bridge) onDestroy(bridge->owner);
    if(enabled) {
        reshade::unregister_event<reshade::addon_event::reshade_present>(onFrame);
        reshade::unregister_event<reshade::addon_event::destroy_effect_runtime>(onDestroy);
    }
    reshade::unregister_addon(self,host);
}
}


