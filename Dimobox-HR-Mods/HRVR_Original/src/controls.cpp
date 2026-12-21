#include "controls.hpp"
#include "hl2_models.hpp"
#include <reshade.hpp>
#include <cstdio>
#include <cstdlib>

namespace {
constexpr wchar_t posePath[]=L"data\\scriptsbin64\\gameplay\\debug\\dimobox_xr_pose.txt";
float setting(const wchar_t* name,float fallback,float lo,float hi) {
    wchar_t text[64]{};
    GetPrivateProfileStringW(L"VR",name,L"",text,64,L".\\DimoboxVR.ini");
    wchar_t *end=nullptr;
    float number=wcstof(text,&end);
    return end!=text && !*end && std::isfinite(number)?std::clamp(number,lo,hi):fallback;
}
void moveMouse(int dx,int dy) {
    INPUT event{};
    event.type=INPUT_MOUSE;
    event.mi.dx=dx; event.mi.dy=dy; event.mi.dwFlags=MOUSEEVENTF_MOVE;
    SendInput(1,&event,sizeof event);
}
void pointAt(HWND hwnd,float u,float v) {
    RECT rc{};
    if(!GetClientRect(hwnd,&rc) || rc.right<=0 || rc.bottom<=0) return;
    POINT dest{LONG(u*(rc.right-1)),LONG(v*(rc.bottom-1))};
    if(ClientToScreen(hwnd,&dest) && GetForegroundWindow()==hwnd && WindowFromPoint(dest)==hwnd)
        SetCursorPos(dest.x,dest.y);
}
}
void Settings::load() {
    vfov=setting(L"VerticalFov",95,55,120);
    scale=setting(L"EyeScale",1.10f,.5f,1.3f);
    separation=setting(L"StereoStrength",1,0,1.7f);
    snap=setting(L"SnapDegrees",30,10,90);
    mouse=setting(L"FallbackMouseCountsPerDegree",10,1,150);
    smooth=setting(L"SmoothTurn",0,0,1)!=0;
    point=setting(L"IndependentAim",1,0,1)!=0;
    controllerMove=setting(L"ControllerRelativeMove",1,0,1)!=0;
    markers=setting(L"HandMarkers",0,0,1)!=0;
    gloves=setting(L"Gloves",1,0,1)!=0;
    manualReload=setting(L"ManualReload",1,0,1)!=0;
    english=setting(L"EnglishWheel",0,0,1)!=0;
    hipDrop=setting(L"HipDropMeters",.69f,.38f,.9f);
    lean=setting(L"LeanMeters",.28f,0,.4f);
}
void Controls::startMods(ID3D11Device* device,bool isFlat,bool hasModels,bool hasPhysgun) {
    catalog.physics=hasPhysgun;
    flat=motion.flat=motion.info.flat=isFlat;
    motion.info.catalog=&catalog;
    modsEnabled=menu.init(device);
    if(!modsEnabled) { vrLog("Mods UI failed");return; }
    options.assetsHL2=hasModels;
    options.assetsMaps=mods::maps();
    options.range=mods::rangeAvailable();
    options.hl2=hasModels && mods::option(flat,L"HL2");
    options.sandbox=mods::option(flat,L"Sandbox");
    options.reduxMaps=GetFileAttributesW(L"data\\levels\\gm_flatgrass\\gm_flatgrass.metabin")!=INVALID_FILE_ATTRIBUTES &&
                      GetFileAttributesW(L"data\\levels\\gm_construct\\gm_construct.metabin")!=INVALID_FILE_ATTRIBUTES &&
                      GetFileAttributesW(L"data\\files_list_data.cache")!=INVALID_FILE_ATTRIBUTES;
    options.scripts=mods::scripts(flat);
    options.english=settings.english;
    const int defaults[]={0,'3','4','5','6','7','8','9','0',VK_OEM_MINUS,VK_OEM_PLUS,VK_OEM_4,VK_OEM_6,VK_OEM_5};
    for(int id=1;id<=13;id++) {
        const std::string name=mods::names[id];
        int key=GetPrivateProfileIntW(L"Keys",std::wstring(name.begin(),name.end()).c_str(),defaults[id],mods::ini);
        customKeys[id]=(key>=8&&key<255)?key:defaults[id];
    }
    if(!flat && hasModels)vrLog("HLVR interaction sounds=%d",audio.loadVR());
    vrLog("Mods PC=%d HL2=%d audio=%d maps=%d scripts=%d",flat,options.assetsHL2,
          hasModels?audio.load():0,options.assetsMaps,int(options.scripts.size()));
}
static bool readCatalog(ModOptions& o,int map,int count){
    std::ifstream in("dimobox_catalog.txt",std::ios::binary|std::ios::ate);
    if(!in || in.tellg()>1024*1024)return false;
    in.seekg(0);
    std::string line;
    if(!std::getline(in,line) || line!=std::to_string(map)+" "+std::to_string(count))return false;
    decltype(o.catalog) entries;
    for(int i=0;i<count;i++){
        if(!std::getline(in,line))return false;
        size_t tab=line.find('\t');
        if(!tab || tab>20 || line.size()<=tab+1 || line.size()>tab+97 ||
            line.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_",tab+1)!=line.npos)return false;
        entries.emplace_back(line.substr(0,tab),line.substr(tab+1));
    }
    if(!std::getline(in,line) || line!="end")return false;
    o.catalog.swap(entries);
    vrLog("Redux catalog loaded, %d entries",count);
    return true;
}
void Controls::sandboxCommand(int command){
    if(!command)return;
    if(motion.reduxAction){options.reduxResult=2;options.reduxReason=5;return;}
    motion.reduxId=motion.reduxId>=999999999?1:motion.reduxId+1;
    motion.reduxAction=command;
    sandboxSent=GetTickCount64();
    vrLog("Redux dispatch id=%d action=%d",motion.reduxId,command);
}
void Controls::drawMods(reshade::api::effect_runtime* rt,ID3D11Texture2D* color,HWND hwnd,ID3D11Texture2D* spawnSurface){
    if(!modsEnabled)return;
    options.cheats=feedback.cheats;
    options.reduxActive=script && playing && options.sandbox && feedback.reduxMap!=0;
    if(!mainMenu()){
        menu.draw(rt,color,false,!flat,options,spawnSurface);
        if(options.reduxActive && options.spawn){
            if(options.spawn==8 && catalog.physics && options.assetsHL2){
                selectedTool=0;
                options.hl2=true;
                motion.hl2=WeaponCatalog::physgun;
                motion.triggerBlock=true;
            }else if(flat && (options.spawn==8 || options.spawn==9)){
                selectedTool=options.spawn-7;
                motion.hl2=0;
            }else{
                if(options.spawn==22 || (options.spawn>=17 && options.spawn<=19))selectedTool=0;
                sandboxCommand(options.spawn);
            }
        }
        options.spawn=0;
        return;
    }
    const auto oldHL2=options.hl2,oldSandbox=options.sandbox;
    const auto oldScripts=options.scripts;
    menu.draw(rt,color,mainMenu(),!flat,options);
    auto save=[&](const std::wstring& key,bool value){
        if(!mods::save(flat,key,value))vrLog("Cannot save mod option, error %lu",GetLastError());
    };
    if(oldHL2!=options.hl2)save(L"HL2",options.hl2);
    if(oldSandbox!=options.sandbox)save(L"Sandbox",options.sandbox);
    for(size_t i=0;i<options.scripts.size();i++)
        if(options.scripts[i].second!=oldScripts[i].second)
            save(L"Script_"+options.scripts[i].first,options.scripts[i].second);
    if(options.map){
        const int map=options.map; options.map=0;
        if(map>=3 && map<=6 && options.sandbox && (map<=4 || options.reduxMaps)){
            sandboxCommand(map<=4?map-2:map+10);
            return;
        }
        bool sent=mainMenu() && options.sandbox && mods::requestMap(hwnd,map==7?3:map);
        vrLog("Map request %d sent=%d",map,sent);
    }
}
void Controls::restartScript(bool focused,ULONGLONG now){
    if(!retry || script)retry=now+4000;
    bool send=modsEnabled && focused && !script && now>=retry && !(GetAsyncKeyState(VK_F8)&0x8000);
    if(send){retry=now+5000;vrLog("Reattach game script");}
    setKey(VK_F8,send);
}
void Controls::attachments(int id,bool change,bool pulse,bool zoom){
    auto& g=motion.info;
    g.sensor=g.zoom=false;g.optic=0;
    if(iw5::ready && iw5::valid(id)){
        int n=id-iw5::first;
        if(change && !prevSight)optic[n]=(optic[n]+1)%5;
        if(pulse && !prevSensor)sensor[n]=!sensor[n];
        g.optic=optic[n];g.sensor=sensor[n];g.zoom=zoom;
    }
    prevSight=change;prevSensor=pulse;
}
void Controls::stepFlat(bool focused,Actions& actions,reshade::api::effect_runtime* rt){
    const auto now=GetTickCount64();
    const float dt=lastTime?std::min(.12f,float(now-lastTime)*.001f):0.f;lastTime=now;
    sampleAck(now,actions);
    restartScript(focused,now);
    bool live=focused && script && playing && options.hl2 && !menu.open() && !driving();
    active=live;
    auto key=[&](int k){
        if(!focused)return false;
        if(GetAsyncKeyState(k)&0x8000)return true;
        if(!rt)return false;
        if(k==VK_LBUTTON || k==VK_RBUTTON)
            return rt->is_mouse_button_down(k-1) || rt->is_mouse_button_pressed(k-1);
        return rt->is_key_down(k) || rt->is_key_pressed(k);
    };
    if(!live && !menu.open())motion.hl2=0;
    for(int id=1;id<catalog.count();id++){
        bool down=key(customKeys[id]);
        if(live && down && !previousCustom[id]) {motion.hl2=id;selectedTool=0;}
        previousCustom[id]=down;
    }
    const bool phys=key('P');
    if(live && catalog.physics && phys && !prevPhys){motion.hl2=WeaponCatalog::physgun;selectedTool=0;}
    prevPhys=phys;
    bool next=key(VK_OEM_PERIOD),back=key(VK_OEM_COMMA);
    if(live && iw5::ready && ((next&&!prevNext)||(back&&!prevBack))){
        int n=iw5::valid(motion.hl2)?motion.hl2-iw5::first:(next?-1:0);
        motion.hl2=iw5::first+(n+(next?1:iw5::size-1))%iw5::size;
        selectedTool=0;
    }
    prevNext=next;prevBack=back;
    attachments(live?motion.hl2:0,key(VK_F6),key(VK_F7),key(VK_RBUTTON));
    if(!menu.open() && (key('1')||key('2'))){motion.hl2=0;selectedTool=0;}
    if(!options.sandbox || !feedback.reduxMap || driving())selectedTool=0;
    const bool usingTool=selectedTool && !(feedback.cheats&1) && focused && playing && script && !menu.open();
    motion.info.sandboxTool=usingTool?selectedTool:0;
    if(usingTool){active=true;motion.hl2=0;}
    motion.hl2Buttons=(usingTool || (live && motion.hl2)) && !menu.swallowingClick()
        ?int(key(VK_LBUTTON))+2*(!iw5::valid(motion.hl2) && key(VK_RBUTTON))+4*key('R'):0;
    if(motion.hl2==WeaponCatalog::physgun && (motion.hl2Buttons&1))
        motion.hl2Buttons|=(key(VK_UP)?8:key(VK_DOWN)?16:0)|(key(VK_LEFT)?32:key(VK_RIGHT)?64:0);
    auto& i=motion.info;
    if(!live || usingTool)i.hl2Weapon=0;
    i.shotAge=std::min(10.f,i.shotAge+dt);
    const float moving=(key('W')||key('A')||key('S')||key('D'))?(key(VK_SHIFT)?1.f:.65f):0.f;
    i.hl2Speed+=(moving-i.hl2Speed)*std::min(1.f,9.f*dt);
    const bool run=(live || usingTool) && moving>.9f && !key(VK_CONTROL) &&
        !i.terminal && i.reloadProgress<0 && i.shotAge>.23f && !(motion.hl2Buttons&3);
    i.sprint+=((run?1.f:0.f)-i.sprint)*(1.f-std::exp(-dt*(run?10.f:18.f)));
    i.hudTimeMs=now;i.english=settings.english;
    // Keep the handshake alive in menus, but let Redux own all native input.
    if(usingTool || motion.hl2 || enabled || now-lastPublish>=40){
        publish(usingTool || (live && motion.hl2),0,false,{0,0,-1});
        lastPublish=now;
    }
}
void Controls::setKey(unsigned code,bool on) {
    if(keys[code]==on) return;
    if(on && !flat && (!inputWindow || GetForegroundWindow()!=inputWindow || IsIconic(inputWindow)))return;
    INPUT e{};
    if(code==VK_LBUTTON || code==VK_RBUTTON) {
        e.type=INPUT_MOUSE;
        e.mi.dwFlags=code==VK_LBUTTON?(on?MOUSEEVENTF_LEFTDOWN:MOUSEEVENTF_LEFTUP):
                                      (on?MOUSEEVENTF_RIGHTDOWN:MOUSEEVENTF_RIGHTUP);
    } else {
        e.type=INPUT_KEYBOARD;
        e.ki.wScan=WORD(MapVirtualKeyW(code,MAPVK_VK_TO_VSC));
        e.ki.dwFlags=KEYEVENTF_SCANCODE|(on?0:KEYEVENTF_KEYUP);
        if(code>=VK_LEFT&&code<=VK_DOWN) e.ki.dwFlags|=KEYEVENTF_EXTENDEDKEY;
    }
    if(SendInput(1,&e,sizeof e)==1) keys[code]=on;
}
void Controls::release() {
    for(unsigned i=0;i<256;++i) if(keys[i]) setKey(i,false);
    rightTrigger=leftTrigger=false;
}
void Controls::publish(bool enable,float pitch,bool aiming,tracking::Vec ray) {
    if(!seq) seq=unsigned(GetTickCount64()%10000000)+1;
    // An exclusive write keeps the reader from consuming a partial pose. No executable text.
    HANDLE file=CreateFileW(posePath,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE) return;
    char data[640];
    int length=motion.encode(data,sizeof data,++seq,enable,turning.yaw,pitch,aiming,ray);
    DWORD written=0;
    if(length>0 && length<int(sizeof data) && WriteFile(file,data,DWORD(length),&written,nullptr)
       && written==DWORD(length)) enabled=enable;
    CloseHandle(file);
}
void Controls::sampleAck(ULONGLONG now,Actions& actions) {
    if(now-lastRead<(active?7:35)) return;
    lastRead=now;
    if(options.hl2 && !options.scripts.empty() && (!active || !lastCatalog || now-lastCatalog>=6000) && now-lastCatalog>=600) {
        lastCatalog=now;
        std::ifstream weapons("dimobox_weapons.txt",std::ios::binary|std::ios::ate);
        if(weapons && weapons.tellg()>0 && weapons.tellg()<=1024) {
            weapons.seekg(0);
            if(catalog.extend(weapons)) {
                for(int id=WeaponCatalog::builtin;id<catalog.count();id++){
                    const auto* entry=catalog.get(id);
                    customKeys[id]=entry->key;
                    vrLog("Registered script weapon slot=%d model=%d VK=%d",id,entry->model,entry->key);
                }
            }
        }
    }
    HANDLE file=CreateFileW(L"dimobox_xr_ack.txt",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,
                            nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file!=INVALID_HANDLE_VALUE) {
        char data[512]{}; DWORD got=0;
        if(ReadFile(file,data,sizeof data-1,&got,nullptr)) {
            motion::Feedback next;
            if(next.read(data) && next.seq>ack && next.seq<=seq && seq-next.seq<180) {
                if(hasFeedback && playing && next.game && active && now-lastAck<400){
                    using Sound=mods::Audio;
                    const int model=catalog.model(next.hl2);
                    bool mw=iw5::valid(next.hl2);
                    bool manual=!flat && motion.manual && manualFor(model,next.hl2) && next.hl2==feedback.hl2;
                    if(manual && next.loadPhase!=feedback.loadPhase){
                        if(next.loadPhase==1 && !audio.mwPlay(next.hl2,1))audio.cue(model,Sound::Eject);
                        if(!mw && next.loadPhase==0 && (feedback.loadPhase==2 || model==2))audio.cue(model,Sound::Release);
                    }
                    if(next.shots>feedback.shots) {
                        motion.info.shotAge=0;
                        if(!audio.mwPlay(next.hl2,0))audio.play(catalog.model(next.hl2),false);
                        bool heavy=model==2 || model==5 || model==7;
                        actions.haptic(motion.info.mainHand,heavy?.94f:.68f,heavy?.077f:.044f);
                        if(motion.info.twoHand) actions.haptic(1-motion.info.mainHand,.19f,.025f);
                    }
                    if(mw && next.hl2==feedback.hl2){
                        if(manual && next.reloadCount>feedback.reloadCount)audio.mwPlay(next.hl2,2);
                        if(!manual && next.reload>=0){
                            auto& item=iw5::items[next.hl2-iw5::first];
                            for(int j=0;j<3;j++)
                                if(feedback.reload<item.mark[j]*1000 && next.reload>=item.mark[j]*1000)audio.mwPlay(next.hl2,j+1);
                        }
                    }else if(!mw && next.reloadCount>feedback.reloadCount && (!manual || !audio.cue(model,Sound::Insert)))audio.play(model,true);
                    if(next.emptyCount>feedback.emptyCount){
                        if(manual)audio.cue(model,Sound::Empty);
                        actions.haptic(motion.info.mainHand,.15f,.015f);
                    }
                    for(int i=0;i<2;++i)
                        if(next.contact[i]>feedback.contact[i]) actions.haptic(i,.48f,.052f);
                }
                if(next.blinkState && (next.blinkId!=feedback.blinkId || next.blinkReason!=feedback.blinkReason)){
                    constexpr const char* reason[]={"clear","floor","range","corridor","slope","ceiling","edge","landing","navigation"};
                    vrLog("Teleport %d: %s",next.blinkId,reason[next.blinkReason]);
                }
                if(next.errors!=feedback.errors) vrLog("Script diagnostics %u",next.errors);
                if(next.terminal!=feedback.terminal) vrLog("Upgrade terminal state=%d points=%d",next.terminal,next.skillPoints);
                if(next.achievementIndex && next.achievementSerial!=feedback.achievementSerial)
                    vrLog("Achievement display key=%d tier=%d",next.achievementIndex,next.achievementStars);
                if(!hasFeedback || next.equipped!=feedback.equipped || next.modeCurrent!=feedback.modeCurrent ||
                   next.bladeHidden!=feedback.bladeHidden || next.gunHidden!=feedback.gunHidden)
                    vrLog("Inventory slot=%d mode=%d available=%d VR gun=%d sword=%d",next.equipped,
                          next.modeCurrent,next.modeMask,next.gunHidden,next.bladeHidden);
                if(next.hl2!=feedback.hl2 || next.warned!=feedback.warned)
                    vrLog("Arsenal id=%d clip=%d reserve=%d warning=%d",next.hl2,next.ammo,next.reserve,next.warned);
                if(next.reduxId==motion.reduxId && motion.reduxAction){
                    vrLog("Redux result id=%d action=%d result=%d reason=%d",next.reduxId,motion.reduxAction,next.reduxResult,next.reduxReason);
                    if(motion.reduxAction>=3 && motion.reduxAction!=15 && motion.reduxAction!=16){
                        options.reduxResult=next.reduxResult;
                        options.reduxReason=next.reduxReason;
                    }
                    motion.reduxAction=0;
                }
                if(next.reduxMap!=feedback.reduxMap){
                    options.catalog.clear();selectedTool=0;
                    vrLog("Redux arena=%d",next.reduxMap);
                }
                if(next.reduxMap && next.reduxCount && int(options.catalog.size())!=next.reduxCount)
                    readCatalog(options,next.reduxMap,next.reduxCount);
                feedback=next;
                hasFeedback=true;
                lastAck=now; ack=next.seq; playing=next.game!=0;
                if(playing) motion.accept(next);
            }
        }
        CloseHandle(file);
    }
    if(motion.reduxAction && now-sandboxSent>8000){
        vrLog("Redux action expired: %d",motion.reduxAction);
        motion.reduxAction=0;options.reduxResult=2;options.reduxReason=5;
    }
    bool alive=lastAck && now-lastAck<850;
    if(script!=alive) vrLog("Squirrel heartbeat: %s",alive?"present":"expired");
    script=alive;
}
void Controls::suspend() {
    release();
    inputWindow=nullptr;
    mainScreen={};
    arenaInput={};
    if(enabled) publish(false,0,false,{0,0,-1});
    first=true; active=false; lastTime=lastAck=lastRead=0;trackingMask=4; script=playing=false;
    motion.suspend(); hasFeedback=ownedWheel=false;
    motion.info.laserOffset={};
    motion.info.laserLength=0;
    motion.spawnPanel=false;
    motion.upgrade=motion.info.upgrade=0;
    upgradeStick=false;
    remainderX=remainderY=0;
}
void Controls::step(HWND hwnd,const VrFrame& f,Actions& actions,float aspect,EyeView& out,bool floatingSpawn,bool desktop) {
    using namespace tracking;
    inputWindow=desktop?hwnd:nullptr;
    if(!desktop){
        for(unsigned k=0;k<256;k++)if(keys[k])setKey(k,false);
    }
    auto now=GetTickCount64();
    float dt=lastTime?float(now-lastTime)*.001f:0;
    lastTime=now;
    sampleAck(now,actions);
    const auto& left=f.hand[0]; const auto& right=f.hand[1];
    motion.info.laserOffset={};
    motion.info.laserLength=0;
    motion.spawnPanel=false;
    motion.info.blinkState=0;
    const unsigned tracking=(left.grip.ok?1:0)|(right.grip.ok?2:0);
    if(tracking!=trackingMask){
        vrLog("Tracked Touch grips: left=%d right=%d",int(left.grip.ok),int(right.grip.ok));
        trackingMask=tracking;
    }
    auto edge=[&](int i,bool state) {
        bool hit=state && !shortcuts[i]; shortcuts[i]=state;return hit;
    };
    auto down=[desktop](int vk){return desktop && (GetAsyncKeyState(vk)&0x8000)!=0;};
    if(edge(0,down(VK_F9))) {
        mode=(mode+1)%3;
        vrLog("View mode: %s",mode==0?"auto":mode==1?"game":"screen");
        actions.haptic(0,.35f,.04f);
    }
    if(edge(1,down(VK_F11))) settings.smooth=!settings.smooth;
    bool game=(mode==1 && !script) || (mode!=2 && script && playing);
    if(active!=game) {
        active=game;
        motion.suspend();
        release();
        first=true;
        vrLog("View: %s",active?"game":"menu");
    }
    out.menu=!game;
    auto head=angles(f.head);
    const int terminal=game && script && playing ? feedback.terminal : 0;
    const bool upgradeToggle=edge(3,left.b2);
    if(!terminal) {
        motion.upgrade=0;
    }else if(motion.upgrade && (upgradeToggle || (right.b2 && terminal!=2))) {
        motion.upgrade=0;
        motion.terminal.blocked=true;
    }else if(upgradeToggle && terminal!=2) {
        motion.upgrade=1;
        motion.terminal.blocked=true;
        upgradeStick=true;
    }
    if(motion.upgrade){
        const float x=left.sx,y=left.sy;
        if(std::max(std::abs(x),std::abs(y))<.35f)upgradeStick=false;
        else if(!upgradeStick && terminal!=2 && std::max(std::abs(x),std::abs(y))>.7f) {
            upgradeStick=true;
            const int prior=motion.upgrade-1;
            motion.upgrade=std::abs(x)>std::abs(y) ?
                1+((prior/15+(x>0?1:2))%3)*15+prior%15 :
                1+(prior/15)*15+(prior%15+(y<0?1:14))%15;
            motion.terminal.blocked=true;
            actions.haptic(0,.15f,.02f);
        }
    }
    motion.info.upgrade=motion.upgrade;
    motion.info.upgradeStatus=feedback.upgrade==motion.upgrade?feedback.upgradeStatus:0;
    const bool sandbox=modsEnabled && game && options.reduxActive && !terminal;
    bool arsenalAvailable=!driving() && options.hl2 && game && script && playing && !terminal;
    bool customPage=!menu.open() && arsenalAvailable && right.grip.ok && left.grip.ok && (left.b2 || (motion.hl2 && right.click));
    auto& input=arenaInput;
    // Y + L3 changes arsenal page. Do not also toggle the sandbox or use X.
    input.update(sandbox && !customPage,menu.open(),left,right,now);
    const bool use=!customPage && input.use;
    if(sandbox && (menu.open() || input.toggle)){
        if(input.toggle)actions.haptic(0,.28f,.035f);
        mainScreen.update(true,!menu.open(),f.head);
        rightTrigger=button(right.trigger,rightTrigger);
        menu.navigate(!input.blockMove && left.sy>.6f,!input.blockMove && left.sy<-.6f,
                      !input.blockAccept && right.b1,!input.blockBack && (right.b2||left.menu),
                      input.toggle,input.blockMove?0.f:left.sx);
        out.menu=!floatingSpawn && menu.open();
        out.spawn=menu.open();
        out.roll=out.menu?0:head.roll;
        bool onPanel=right.aim.ok && mainScreen.anchor.ok &&
            project(pointerRay(mainScreen.anchor,right.aim,true,0),floatingSpawn?16.f/9.f:aspect,
                    settings.vfov,true,out.cursorX,out.cursorY,true);
        menu.point(onPanel?out.cursorX:-1,onPanel?out.cursorY:-1,onPanel && rightTrigger && !input.blockClick);
        for(unsigned k=0;k<256;k++)if(keys[k] && k!=VK_F8)setKey(k,false);
        turning.advance(head.yaw,0,false,dt,settings.snap);
        lastPitch=head.pitch;
        motion.update(f,dt,false,settings.hipDrop,settings.lean);
        motion.triggerBlock=true;
        motion.hl2Buttons=0;
        motion.blink.cancel();
        motion.spawnPanel=true;
        publish(true,head.pitch,false,{0,0,-1});
        return;
    }
    auto& panel=motion.info;
    if(terminal || motion.terminal.state || customPage) motion.wheel.reset(panel);
    if(customPage){
        if(!ownedWheel){panel.highlighted=motion.hl2;panel.arsenalPage=iw5::page(motion.hl2);}
        if(iw5::ready && left.click && !prevPage){
            panel.arsenalPage=(panel.arsenalPage+1)%4;
            panel.highlighted=iw5::start(panel.arsenalPage);
            actions.haptic(0,.19f,.025f);
        }
        panel.arsenal=panel.wheel=true;
        int first=iw5::start(panel.arsenalPage);
        const int index=first+motion::arsenalSector(right.sx,right.sy,catalog.sector(panel.highlighted)-first,
            panel.arsenalPage?iw5::amount(panel.arsenalPage):catalog.sectors());
        const int next=catalog.weapon(index);
        if(next!=panel.highlighted)actions.haptic(1,.15f,.020f);
        panel.highlighted=next;
    } else if(ownedWheel){
        if(arsenalAvailable && left.grip.ok && right.grip.ok) {
            motion.hl2=panel.highlighted; actions.haptic(1,.32f,.048f);
        }
        panel.arsenal=panel.wheel=false;
        motion.wheel.waitCenter=true;motion.triggerBlock=true;
    }
    prevPage=left.click;
    attachments(customPage?panel.highlighted:motion.hl2,customPage && left.b1,customPage && right.b2,false);
    ownedWheel=customPage;
    bool clickReleased=!terminal && !customPage && motion.wheel.step(motion.info,f,game && script && playing,dt);
    if(motion.wheel.moved) actions.haptic(motion.info.mainHand,.15f,.02f);
    if(motion.wheel.confirmed) actions.haptic(motion.info.mainHand,.30f,.04f);
    bool recenter=edge(2,down(VK_F10))||clickReleased;
    const bool nativeMenu=script && hasFeedback && (feedback.menuPage || feedback.mainMenu);
    out.deathView=mode!=2 && !game && !nativeMenu && script && hasFeedback && feedback.dying;
    out.cinema=!game && !nativeMenu && !out.deathView;
    mainScreen.update(!game,first || recenter,f.head,out.cinema);
    if(first || recenter) {
        motion.suspend();
        turning.reset(head.yaw);
        lastPitch=head.pitch;
        remainderX=remainderY=0;
        if(recenter) actions.haptic(1,.35f,.035f);
        first=false;
    }
    // Reattach the script only when the heartbeat is missing.
    if(modsEnabled)restartScript(desktop,now);
    else setKey(VK_F8,recenter && !script && !down(VK_F8));
    bool stickBusy=customPage || right.click || motion.wheel.waitCenter || motion.upgrade;
    auto& blink=motion.blink;
    bool blinkFresh=feedback.blinkId==blink.id && now-lastAck<145;
    const bool movingProp=motion.hl2==WeaponCatalog::physgun && f.hand[motion.info.mainHand].trigger>.35f;
    bool teleport=blink.step(!movingProp && game && script && playing && !stickBusy && !terminal && !driving() &&
        !recenter && !feedback.heldMask && !(feedback.cheats&1) && right.aim.ok && right.grip.ok,
        right.sx,right.sy,dt,blinkFresh && feedback.blinkState==1,
        button(right.trigger,rightTrigger) && !rightTrigger,button(right.trigger,rightTrigger));
    stickBusy|=teleport;
    float dx=turning.advance(head.yaw,game&&!stickBusy&&!movingProp?right.sx:0,settings.smooth,dt,settings.snap);
    float dy=lastPitch-head.pitch;
    lastPitch=head.pitch;
    out.roll=game?head.roll:0;
    bool live=game && script && playing && !recenter;
    if(game){
        bool spare=motion.info.spare,back=motion.loading.back;
        motion.update(f,dt,live && !terminal && !driving(),settings.hipDrop,settings.lean);
        int id=motion.info.hl2Weapon;
        if(!spare && motion.info.spare)audio.cue(id,mods::Audio::Grab);
        if(!back && motion.loading.back && !audio.mwPlay(motion.info.selectedId,3))audio.cue(id,mods::Audio::Pull);
        if(motion.dropSound)audio.cue(id,mods::Audio::Drop);
    }
    if(terminal || teleport) motion.triggerBlock=true;
    if(blink.aiming){
        blink.pos=motion::camera(f.head,motion::operator-(motion::xyz(right.aim),motion::xyz(f.head)),head.roll);
        blink.dir=motion::unit(motion::camera(f.head,rotate(right.aim,{0,0,-1}),head.roll));
        if(blinkFresh && feedback.blinkState){
            auto& g=motion.info;
            g.blinkState=feedback.blinkState;
            g.blinkOrigin=motion::xyz(right.aim);
            g.blinkDir=rotate(right.aim,{0,0,-1});
            Vec target{feedback.bx*.01f,feedback.bz*.01f,-feedback.by*.01f};
            g.blinkTarget=motion::operator+(motion::xyz(f.head),rotate(f.head,unroll(target,-head.roll)));
        }
    }
    motion.terminal.update(live ? terminal : 0,right,button(right.trigger,rightTrigger));
    auto& state=motion.info;
    const int main=state.mainHand;
    if(live) {
        if(state.twoHand!=support){
            support=state.twoHand;
            vrLog("Support grip %s, slot=%d",support?"engaged":"released",state.slot);
        }
        for(int i=0;i<2;++i) if(motion.pulseMask&(1<<i)) actions.haptic(i,.28f,.038f);
    }
    Vec ray{0,0,-1};
    if(!game && nativeMenu){
        if(button(left.trigger,leftTrigger) && !leftTrigger && left.aim.ok)menuHand=0;
        if(button(right.trigger,rightTrigger) && !rightTrigger && right.aim.ok)menuHand=1;
        if(!f.hand[menuHand].aim.ok && f.hand[1-menuHand].aim.ok)menuHand=1-menuHand;
    }else if(!game)menuHand=1;
    const auto& aim=f.hand[game?1:menuHand].aim;
    if(aim.ok) ray=pointerRay(mainScreen.anchor.ok?mainScreen.anchor:f.head,aim,!game,head.roll,mainScreen.distance());
    bool independent=live && !driving() && !terminal && settings.point && state.slot!=0 && motion.hands[main].valid;
    if(independent) {
        ray=motion.hands[main].dir;
        if((state.hl2Weapon==9 || state.hl2Weapon==12) && f.hand[main].aim.ok)
            ray=pointerRay(f.head,f.hand[main].aim,false,head.roll);
    }
    bool pointer=!game && !out.deathView && aim.ok && project(ray,aspect,settings.vfov,true,out.cursorX,out.cursorY,false,out.cinema);
    if(independent && !teleport && !state.wheel && state.drawGun && (state.slot==1 || state.slot==2)){
        state.laserOffset=state.selectedId==WeaponCatalog::physgun ? Vec{0,.056f,-.6227f} : iw5::valid(state.selectedId) ? weaponRig(state.hl2Weapon,state.selectedId).tip : state.hl2Weapon ? Hl2Models::laserOffset(state.hl2Weapon) :
            (state.slot==1 ? Vec{0,.185f,-.59f} : Vec{0,.18f,-.60f});
        if(!main && state.hl2Weapon>0 && state.hl2Weapon<=11 && vrRigs[state.hl2Weapon].ready)
            state.laserOffset.x*=-1;
        if(now-lastAck<300 && feedback.laserCm>0)state.laserLength=feedback.laserCm*.01f;
    }
    bool custom=motion.hl2 || state.hl2Weapon;
    motion.hl2Buttons=0;
    bool weaponLive=live && custom && !terminal && !stickBusy && !motion.triggerBlock &&
        motion.hands[main].valid && motion.hl2==state.selectedId;
    bool secondary=motion.alternate(f,live && !terminal && !stickBusy && !motion.triggerBlock,dt);
    int trigger=int(motion.hands[main].trigger)+2*secondary;
    const bool splitB=state.manualLoad && state.hl2Weapon<=4 && motion.hl2==state.selectedId;
    bool eject=motion.eject.update(splitB && weaponLive && !input.blockBack && right.grip.ok ?
        state.selectedId:0,right.b2,dt);
    if(motion.manual && manualFor(state.hl2Weapon,state.selectedId) && motion.hl2==state.selectedId){
        int feedbackPulse=0;
        motion.loading.revolver(state,f.hand[main].grip,weaponLive && !trigger && !eject && !state.nearSlot[main],motion.squeezed[main],dt,feedbackPulse);
        if(state.spin!=0)state.laserLength=0;
        motion.hl2Buttons=motion.loading.buttons(state,weaponLive,eject,trigger,feedbackPulse);
        if(feedbackPulse)actions.haptic(main,.29f,.04f);
    }else if(weaponLive)motion.hl2Buttons=trigger+4*use;
    if(weaponLive && motion.hl2==WeaponCatalog::physgun && (trigger&1))
        motion.hl2Buttons|=(right.sy>.45f?8:right.sy<-.45f?16:0)|(right.sx<-.45f?32:right.sx>.45f?64:0);
    publish(game && !recenter,head.pitch,independent,ray);
    if(game && !script && !recenter) {
        // Explicit forced mode only. No desktop mouse movement in auto on a missing heartbeat.
        remainderX+=dx*settings.mouse; remainderY+=dy*settings.mouse;
        int x=int(std::round(remainderX)), y=int(std::round(remainderY));
        if(desktop && (x||y) && GetForegroundWindow()==hwnd) moveMouse(x,y);
        remainderX-=x;remainderY-=y;
    }
    bool old=menuHand?rightTrigger:leftTrigger;
    rightTrigger=button(right.trigger,rightTrigger);
    leftTrigger=button(left.trigger,leftTrigger);
    const bool click=menuHand?rightTrigger:leftTrigger;
    if(!game && !old && click) actions.haptic(menuHand,.22f,.020f);
    if(!game && mainMenu() && modsEnabled){
        menu.navigate(left.sy>.6f,left.sy<-.6f,right.b1,right.b2||left.menu,left.b1);
        bool over=menu.point(pointer?out.cursorX:-1,pointer?out.cursorY:-1,pointer && click);
        if(over || menu.open() || left.b1){
            if(click)keyLatch=true;
            for(unsigned k=0;k<256;k++)if(keys[k] && k!=VK_F8)setKey(k,false);
            return;
        }
    }
    // Continue publishing headset/controller poses to Redux after wake.
    // Send no Windows clicks or keystrokes to an unrelated desktop window.
    if(!desktop || GetForegroundWindow()!=hwnd){
        if(click)keyLatch=true;
        for(unsigned k=0;k<256;k++)if(keys[k])setKey(k,false);
        return;
    }
    if(!click)keyLatch=false;
    setKey(VK_ESCAPE,!input.blockBack && (left.menu||right.menu||(!game && right.b2)));
    if(!game) {
        if(pointer) pointAt(hwnd,out.cursorX,out.cursorY);
        setKey(VK_LBUTTON,!out.cinema && pointer && click && !keyLatch);
        setKey(VK_RETURN,right.b1||((out.cinema || out.deathView) && rightTrigger));
        setKey(VK_UP,left.sy>.6f);setKey(VK_DOWN,left.sy<-.6f);
        setKey(VK_RIGHT,left.sx>.6f);setKey(VK_LEFT,left.sx<-.6f);
        return;
    }
    float x=left.sx,y=left.sy;
    if(settings.controllerMove && left.aim.ok) {
        float a=(angles(left.aim).yaw-head.yaw)/deg;
        float c=std::cos(a), s=std::sin(a);
        x=left.sx*c+left.sy*s; y=left.sy*c-left.sx*s;
    }
    if(teleport || input.blockMove || motion.upgrade || (stickBusy && state.mainHand==0)) x=y=0;
    setKey('W',y>.32f); setKey('S',y<-.32f);
    setKey('A',x<-.32f); setKey('D',x>.32f);
    // Sprint remains available at full deflection. Avoid repeated Shift
    // edges (Redux dash) when the analog reading hovers at the threshold.
    setKey(VK_SHIFT,!terminal && !teleport && (y>(keys[VK_SHIFT]?.80f:.965f) || (!live && left.squeeze>.6f)));
    setKey(VK_SPACE,!input.blockAccept && !terminal && !motion.terminal.blocked && right.b1);
    setKey(VK_CONTROL,!customPage && !input.blockBack && !terminal && !motion.terminal.blocked && (splitB?motion.eject.crouch:right.b2));
    setKey('E',!terminal && !custom && use);setKey('Q',!terminal && !arsenalAvailable && left.b2);
    if(teleport || terminal || custom || customPage || driving()) {
        setKey(VK_LBUTTON,false);
        setKey(VK_RBUTTON,false);
        return;
    }
    if(live) {
        bool ready=state.slot>0 && state.slot<3 && !motion.triggerBlock && !stickBusy &&
            feedback.equipped==state.slot && feedback.lastSelection==motion.selectId &&
            !state.nearSlot[main] && motion.hands[main].valid;
        setKey(VK_LBUTTON,ready && motion.hands[main].trigger);
        setKey(VK_RBUTTON,ready && secondary &&
            !motion.hands[1-main].grab && !(state.heldMask&(1<<(1-main))));
        return;
    }
    // Forced view without an active game script retains the keyboard mappings.
    setKey(VK_LBUTTON,!recenter && right.grip.ok && rightTrigger);
    setKey(VK_RBUTTON,!recenter && left.grip.ok && leftTrigger && left.squeeze<.08f);
    bool squeeze=button(right.squeeze,stickWasDown);
    if(squeeze && !stickWasDown && GetForegroundWindow()==hwnd) {
        INPUT e{};e.type=INPUT_MOUSE;e.mi.dwFlags=MOUSEEVENTF_WHEEL;e.mi.mouseData=WHEEL_DELTA;
        SendInput(1,&e,sizeof e);
    }
    stickWasDown=squeeze;
}
