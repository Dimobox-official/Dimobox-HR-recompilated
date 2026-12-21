#pragma once
#include "tracking.hpp"
#include "gloves.hpp"
#include <cstdio>
#include <cstdint>

// Inputs in LOCAL space. The game expects components (right, forward, up)
// in a camera frame without roll. Keep the VR origin independent of look pitch.
namespace motion {
using namespace tracking;
inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec operator*(Vec a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline float length(Vec a){return std::sqrt(dot(a,a));}
inline Vec unit(Vec v,Vec fallback={0,0,-1}){
    float n=length(v);
    return n>.00001f?v*(1/n):fallback;
}
inline Vec xyz(const VrPose& p){return {p.p[0],p.p[1],p.p[2]};}
inline Vec camera(const VrPose& p,Vec v,float roll){return unroll(rotate(p,v,true),roll);}
inline bool sane(Vec v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
// Orthonormal frame with local -Z along forward, +Y along up.
inline VrPose basis(Vec point,Vec forward,Vec up) {
    Vec z=unit(forward)*-1.f,x=unit(cross(up,z),{1,0,0}),y=cross(z,x);
    float tr=x.x+y.y+z.z;
    VrPose result{{point.x,point.y,point.z},{0,0,0,1},true};
    auto& q=result.q;
    if(tr>0){
        float s=2*std::sqrt(1+tr);
        q[3]=s*.25f;q[0]=(y.z-z.y)/s;q[1]=(z.x-x.z)/s;q[2]=(x.y-y.x)/s;
    }else if(x.x>y.y && x.x>z.z){
        float s=2*std::sqrt(1+x.x-y.y-z.z);
        q[0]=s*.25f;q[3]=(y.z-z.y)/s;q[1]=(y.x+x.y)/s;q[2]=(z.x+x.z)/s;
    }else if(y.y>z.z){
        float s=2*std::sqrt(1+y.y-x.x-z.z);
        q[1]=s*.25f;q[3]=(z.x-x.z)/s;q[0]=(y.x+x.y)/s;q[2]=(z.y+y.z)/s;
    }else{
        float s=2*std::sqrt(1+z.z-x.x-y.y);
        q[2]=s*.25f;q[3]=(x.y-y.x)/s;q[0]=(z.x+x.z)/s;q[1]=(z.y+y.z)/s;
    }
    return result;
}
// CLN/NRG use kGunFront - kGunGrip from vrplay.inc. The imported guns
// have individual handholds, measured in metres from the HVA grip.
struct FrontGrip {
    float reach,height;
    bool vertical=false;
    float lateral=0;
    Vec offset(Vec forward,Vec up,int main=1,float pull=0) const {
        if(!lateral)return forward*reach+up*height;
        // Handle rotates toward the player's wrist about the side bracket.
        float angle=.50f*pull,arm=lateral-.15f;
        return forward*(reach-arm*std::sin(angle))+up*height+
            unit(cross(forward,up))*(main?-1.f:1.f)*(.15f+arm*std::cos(angle));
    }
};
inline FrontGrip frontGrip(int slot,int hl2Weapon,int selected=0) {
    if(hl2Weapon>=3 && hl2Weapon<=7 && weaponRig(hl2Weapon,selected).ready){
        Vec p=weaponRig(hl2Weapon,selected).front;
        return {-p.z,p.y,hl2Weapon==3 || hl2Weapon==4 || hl2Weapon==7};
    }
    switch(hl2Weapon) {
        case 0: return slot==2?FrontGrip{.32f,.02f}:FrontGrip{.33f,-.01f};
        case 3: return {.187f, .002f,true}; // SMG
        case 4: return {.243f, .002f,true}; // AR2
        case 5: return {.342f,-.004f};      // shotgun pump
        case 6: return {.273f,-.014f};      // crossbow
        case 7: return {.153f,-.012f,true}; // RPG
        case 10: // Measured in the local GMod w_physics and HLVR physcannon rigs.
            return selected==WeaponCatalog::physgun ? FrontGrip{.130f,0,true,.223f}
                                                   : FrontGrip{.12225f,.00806f,true,.21921f};
        default:return {};                 // no foregrip
    }
}
inline Vec foregrip(int slot,Vec forward,Vec up,int hl2Weapon=0){
    return frontGrip(slot,hl2Weapon).offset(forward,up);
}
struct Hand {
    Vec pos{},dir{0,0,-1},up{0,1,0};
    bool valid=false,grab=false,fist=false,trigger=false;
    int bits() const { return (valid?1:0)|(grab?2:0)|(fist?4:0)|(trigger?8:0); }
};
struct Feedback {
    unsigned seq=0,shots=0,contact[2]{},lastSelection=0,errors=0;
    int game=0,equipped=-1,health=-1,armor=-1,ammo=-1,heldMask=0,modeMask=0,modeCurrent=0;
    int bladeHidden=0,bladeVisible=1000,gunHidden=0;
    int ammoFraction=0,xpFraction=0,staminaFraction=0;
    int skillPoints=0,terminal=0,achievementSerial=0,achievementIndex=0,achievementStars=0;
    int mainMenu=0,hl2=0,reserve=0,reload=-1,reloadCount=0,emptyCount=0,warned=0,yaw=0,pitch=0;
    int reduxMap=0,reduxId=0,reduxResult=0,reduxCount=0,vehicle=0;
    int laserCm=0,reduxReason=0,upgrade=0,upgradeStatus=0,menuPage=0,cheats=0;
    int blinkId=0,blinkState=0,bx=0,by=0,bz=0,blinkReason=0;
    bool dying=false;
    int loadPhase=0,loadToken=0,totalXp=-1,kills=-1;
    int radarCount=0,radar[16]{};
    bool read(const char *s) {
        dying=false;loadPhase=loadToken=0;totalXp=kills=-1;
        blinkReason=blinkId=blinkState=0;
        radarCount=0;
        char extra=0;
        int offset=0;
        reduxMap=reduxId=reduxResult=reduxCount=vehicle=0;
        laserCm=reduxReason=0;
        upgrade=upgradeStatus=menuPage=cheats=0;
        int n=std::sscanf(s,"%u %d %u %u %u %d %d %d %d %d %u %u %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %n",
            &seq,&game,&shots,&contact[0],&contact[1],&equipped,&health,&armor,&ammo,
            &heldMask,&lastSelection,&errors,&modeMask,&modeCurrent,&bladeHidden,&bladeVisible,&gunHidden,
            &ammoFraction,&xpFraction,&staminaFraction,&skillPoints,&terminal,&achievementSerial,
            &achievementIndex,&achievementStars,&mainMenu,&hl2,&reserve,&reload,&reloadCount,
            &emptyCount,&warned,&yaw,&pitch,&offset);
        if(n==34 && s[offset]){
            int tail=0;
            if(std::sscanf(s+offset,"%d %d %d %d %d %n",&reduxMap,&reduxId,&reduxResult,&reduxCount,&vehicle,&tail)!=5 ||
               (reduxMap!=0 && reduxMap!=1 && reduxMap!=2 && reduxMap!=15 && reduxMap!=16) ||
               reduxId<0 || reduxId>999999999 || reduxResult<0 || reduxResult>2 ||
               reduxCount<0 || reduxCount>8100 || vehicle<0 || vehicle>2 || (vehicle && !reduxMap))return false;
            if(s[offset+tail]){
                int upgradeTail=0;
                if(std::sscanf(s+offset+tail,"%d %d %n",&laserCm,&reduxReason,&upgradeTail)!=2 ||
                   laserCm<0 || laserCm>3500 || reduxReason<0 || reduxReason>6)return false;
                const char* extension=s+offset+tail+upgradeTail;
                if(*extension) {
                    int menuOffset=0;
                    if(std::sscanf(extension,"%d %d %n",&upgrade,&upgradeStatus,&menuOffset)!=2 ||
                       upgrade<0 || upgrade>45 || upgradeStatus<0 || upgradeStatus>3 || (!upgrade && upgradeStatus))return false;
                    if(extension[menuOffset]){
                        int used=0;
                        if(std::sscanf(extension+menuOffset,"%d %n",&menuPage,&used)!=1 || menuPage<0 || menuPage>1)return false;
                        const char* flags=extension+menuOffset+used;
                        if(*flags){
                            int nFlags=0;
                            if(std::sscanf(flags,"%d %n",&cheats,&nFlags)!=1 || cheats<0 || cheats>3)return false;
                            flags+=nFlags;
                            if(*flags=='D'){
                                if(game || mainMenu || flags[1])return false;
                                dying=true;++flags;
                            }
                            if(*flags=='E'){
                                int end=0;
                                if(!game || std::sscanf(flags,"E %d %d %n",&totalXp,&kills,&end)!=2 ||
                                   totalXp<0 || kills< -1 || kills>10000000)return false;
                                flags+=end;
                            }
                            if(*flags=='M'){
                                int end=0;
                                if(std::sscanf(flags,"M %d %d %n",&loadPhase,&loadToken,&end)!=2 ||
                                   loadPhase<0 || loadPhase>2 || (loadToken!=0 && loadToken!=128))return false;
                                flags+=end;
                            }
                            if(*flags=='T'){
                                int end=0;
                                if(std::sscanf(flags,"T %d %d %d %d %d %n",&blinkId,&blinkState,&bx,&by,&bz,&end)!=5 ||
                                   blinkId<1 || blinkId>99999999 || blinkState<1 || blinkState>2 ||
                                   bx< -1200 || bx>1200 || by< -1200 || by>1200 || bz< -1200 || bz>1200)return false;
                                flags+=end;
                                if(*flags=='P'){
                                    if(std::sscanf(flags,"P %d %n",&blinkReason,&end)!=1 || blinkReason<0 || blinkReason>8)return false;
                                    flags+=end;
                                }
                            }
                            if(*flags){
                                int step=0;
                                if(std::sscanf(flags,"R %d %n",&radarCount,&step)!=1 || radarCount<0 || radarCount>16)return false;
                                flags+=step;
                                for(int i=0;i<radarCount;i++){
                                    if(std::sscanf(flags,"%d %n",&radar[i],&step)!=1 || radar[i]<0 || radar[i]>=80802)return false;
                                    flags+=step;
                                }
                                if(*flags)return false;
                            }
                        }
                    }
                }
            }
        }
        return n==34 && (mainMenu==0||mainMenu==1) && !(game&&mainMenu) &&
            ((hl2>=0 && hl2<WeaponCatalog::limit) || hl2==WeaponCatalog::physgun || iw5::valid(hl2)) && reserve>=0 && reload>=-1 && reload<=1000 &&
            reloadCount>=0 && emptyCount>=0 && (warned==0||warned==1) && skillPoints>=0 && terminal>=0 && terminal<=3 && achievementSerial>=0 &&
            achievementIndex>=0 && achievementIndex<=0x03ffffff && achievementStars>=0 && achievementStars<=3 &&
            (achievementIndex ? achievementSerial>0 : achievementStars==0) &&
            staminaFraction>=0 && staminaFraction<=1000 &&
            ammoFraction>=0 && ammoFraction<=1000 && xpFraction>=0 && xpFraction<=1000 &&
            (gunHidden==0||gunHidden==1) && (bladeHidden==0||bladeHidden==1) &&
            !(gunHidden && bladeHidden) && bladeVisible>=0 && bladeVisible<=1000 &&
            modeMask>=0 && modeMask<32 && modeCurrent>=0 && modeCurrent<=5 &&
            (game==0||game==1) && heldMask>=0 && heldMask<=3 &&
            equipped>=-1 && equipped<=3 && health>=-1 && health<=100 &&
            armor>=-1 && armor<=100 && ammo>=-1;
    }
};
// vrplay.inc uses the upper sector as zero and enumerates clockwise.
// On the PC build slots can be locked, so map the radial index back to
// the original 1-based mode number before sending a selection.
inline int arsenalSector(float x,float y,int fallback,int count=WeaponCatalog::builtin) {
    if(count<1 || count>WeaponCatalog::limit+1) return 0;
    if(!std::isfinite(x)||!std::isfinite(y)||x*x+y*y<.55f*.55f)return fallback;
    return int(std::floor(std::atan2(x,y)*(float(count)/6.28318530718f)+float(count)+.5f))%count;
}
struct Wheel {
    bool down=false,waitCenter=false,moved=false,confirmed=false,cancelled=false;
    int owner=0,modeChoice=0,modeSlot=0;
    unsigned modeId=0;
    float duration=0;
    static int sector(int mask,float x,float y) {
        int slots[5]{},count=0;
        for(int i=0;i<5;++i) if(mask&(1<<i)) slots[count++]=i+1;
        if(!count || x*x+y*y<=.55f*.55f) return 0;
        const float fraction=std::atan2(x,y)/6.28318530718f;
        return slots[int(std::floor(fraction*count+.5f+count))%count];
    }
    void reset(GloveInfo& info) {
        info.wheel=false; info.modeSelected=0;
        down=waitCenter=moved=confirmed=cancelled=false;
    }
    bool step(GloveInfo& info,const VrFrame& f,bool live,float dt) {
        const VrHand& r=f.hand[1];
        const VrHand& h=f.hand[info.mainHand];
        const bool available=live && info.slot>0 && info.slot<=2 && info.modeMask &&
                                h.grip.ok && r.grip.ok;
        moved=confirmed=false;
        if(waitCenter && r.sx*r.sx+r.sy*r.sy<.12f) waitCenter=false;
        if(!r.click) {
            if(!down) return false;
            down=false;
            const bool quick=!info.wheel && !cancelled && r.grip.ok;
            if(info.wheel && available && info.slot==owner && info.modeSelected>0 &&
               (info.modeMask&(1<<(info.modeSelected-1)))) {
                if(info.modeSelected!=info.modeCurrent) {
                    modeChoice=info.modeSelected;modeSlot=owner;++modeId;
                    confirmed=true;
                }
            }
            waitCenter=info.wheel || cancelled;
            info.wheel=false;info.modeSelected=0;
            return quick;
        }
        if(!down) {
            down=true; duration=0; cancelled=false; owner=available?info.slot:0;
        } else duration+=std::clamp(dt,0.f,.1f);
        if(owner && (!available || owner!=info.slot)) cancelled=true;
        if(cancelled || !owner) {info.wheel=false; return false;}
        int choice=sector(info.modeMask,h.sx,h.sy);
        if(!choice && info.mainHand==0) choice=sector(info.modeMask,r.sx,r.sy);
        if(!info.wheel && (duration>=.17f || choice)) {
            info.wheel=true;
            info.modeSelected=info.modeCurrent;
        }
        if(info.wheel && choice && choice!=info.modeSelected) {
            info.modeSelected=choice;moved=true;
        }
        return false;
    }
};
struct Punch {
    Vec previous{};
    bool seen=false,armed=false;
    float cooldown=0;
    unsigned id=0;
    void reset(){ seen=armed=false; }
    void sample(bool fist,Vec pos,float dt){
        cooldown=std::max(0.f,cooldown-dt);
        if(!fist || !sane(pos)){reset();return;}
        if(seen && dt>.0002f && dt<.085f) {
            float speed=length(pos-previous)/dt;
            if(speed<1.3f) armed=true;
            if(speed>2.35f && armed && cooldown<=0){
                armed=false;
                if(speed<12.f){++id;cooldown=.22f;}
            }
        } else armed=false;
        previous=pos;seen=true;
    }
};
// A trigger held while approaching the terminal must never become an accept.
// Wait for release at every transition, including the confirmation dialog.
struct TerminalInput {
    bool blocked=true;
    int state=0,button=0;
    void update(int next,const VrHand& hand,bool trigger) {
        if(next!=state || !hand.grip.ok) blocked=true;
        state=next;
        button=0;
        if(!hand.grip.ok) return;
        if(!trigger && !hand.b1 && !hand.b2) {blocked=false;return;}
        if(!blocked && (state==1 || state==2))
            button=hand.b2?3:trigger?1:hand.b1?2:0;
    }
};
struct Blink {
    bool aiming=false,neutral=false,lockTrigger=false;
    int id=0;
    float confirm=0;
    Vec pos{},dir{};
    void cancel(){aiming=neutral=false;confirm=0;}
    bool step(bool allowed,float x,float y,float dt,bool approved,bool press=false,bool held=false){
        if(!held)lockTrigger=false;
        if(aiming && held)lockTrigger=true;
        if(!allowed || !std::isfinite(x+y) || dt>.18f){cancel();return false;}
        confirm=std::max(0.f,confirm-dt);
        if(aiming){
            if(std::abs(x)>.63f || y<-.22f){cancel();return true;}
            if(y<.3f || (press && approved)){
                aiming=false;
                if(approved)confirm=.11f;
            }
            return true;
        }
        if(confirm>0 || lockTrigger)return true;
        if(std::abs(x)<.25f && std::abs(y)<.25f)neutral=true;
        if(neutral && y>.72f && std::abs(x)<.42f){
            neutral=false;aiming=true;lockTrigger=held;id=id%99999999+1;
        }
        return aiming;
    }
};
// Input in metres, relative to the tracked gun. A pending action is sent
// until echoed by the script. Only the script may change actual inventory.
struct ManualLoad {
    int pending=0,token=0;
    float timeout=0,missing=0,extracted=0;
    bool lastUse=false,cycling=false,back=false,removing=false;
    Vec start{},lastPalm{},lastUp{};
    float wristTime=0,wristTravel=0;
    bool spinKey=false,pocketUsed=false;
    float angular=0,spinPhase=0,swipe=0;
    Vec lastForward{};
    void stopSpin(GloveInfo& g){spinKey=false;angular=spinPhase=swipe=g.spin=0;}
    void revolver(GloveInfo& g,const VrPose& grip,bool live,bool spin,float dt,int& pulses){
        if(!live || !grip.ok || g.hl2Weapon!=2 || pending || g.spare || cycling || g.twoHand || dt>.09f){
            wristTime=wristTravel=0;stopSpin(g);return;
        }
        if(!g.loadPhase){
            wristTime=wristTravel=0;
            if(!spin){stopSpin(g);return;}
            const Vec palm=xyz(grip),front=rotate(grip,{0,0,-1}),up=rotate(grip,{0,1,0});
            if(spinKey && dt>.001f){
                // Pitch or pump the controller. Reverse strokes add momentum
                // to the current rotation. A stationary hand coasts to rest.
                float stroke=dot(palm-lastPalm,up)+.13f*dot(front-lastForward,up);
                float rate=std::abs(stroke)/dt;
                if(rate>.25f && rate<8.f && std::abs(stroke)<.17f){
                    if(!angular)swipe=stroke>0?1.f:-1.f;
                    angular=std::min(35.f,angular+std::min(4.f,(rate-.25f)*dt*43.f));
                }
                angular*=std::exp(-1.32f*dt);
                if(angular<.25f)angular=0;
                float before=spinPhase;
                spinPhase=std::fmod(spinPhase+angular*dt,6.2831853f);
                if(spinPhase<before)pulses|=1<<g.mainHand;
                g.spin=swipe*spinPhase;
            }
            spinKey=true;lastPalm=palm;lastForward=front;
            return;
        }
        stopSpin(g);
        Vec pos=xyz(grip),up=rotate(grip,{0,1,0});
        if(wristTime>0 && dt>.001f){
            float sideways=dot(pos-lastPalm,rotate(grip,{1,0,0}));
            float arc=length(up-lastUp);
            if(std::abs(sideways)<.20f && arc<.8f &&
               (std::abs(sideways)>dt*.82f || arc>dt*4.2f)){
                wristTravel+=std::abs(sideways)+arc*.15f;
                if(wristTravel>=.057f){send(64,g.mainHand,pulses);wristTime=wristTravel=0;return;}
            }else wristTravel=0;
        }
        lastUp=up;lastPalm=pos;wristTime=1;
    }
    void ack(GloveInfo& g,int phase,int echo) {
        if(g.loadPhase!=phase)wristTime=wristTravel=0;
        g.loadPhase=phase;
        token=echo;
        if(pending && (pending&128)==echo)pending=0;
    }
    void send(int action,int hand,int& pulses){
        if(pending)return;
        pending=action|(token^128);
        timeout=1.f;
        pulses|=1<<hand;
    }
    void cancel(GloveInfo& g){
        removing=cycling=back=g.spare=false;
        g.extract=g.pull=missing=0;
    }
    void move(GloveInfo& g,const Hand& main,const Hand& off,Vec shoulder,
              bool active,bool pressed,bool held,bool& used,int& pulses,float dt) {
        if(pending && (timeout-=dt)<=0)pending=0;
        int id=g.hl2Weapon,o=1-g.mainHand;
        if(!active || !manualFor(id,g.selectedId) || !main.valid || (g.heldMask&(1<<o))){
            cancel(g);return;
        }
        // Inside-out tracking can briefly drop a hand behind the shoulder.
        if(!off.valid){
            if((missing+=dt)>.38f)cancel(g);
            return;
        }
        missing=0;
        auto& rig=weaponRig(id,g.selectedId);
        const Vec d=off.pos-main.pos;
        const Vec p={dot(d,cross(main.dir,main.up))*(g.mainHand?1.f:-1.f),
                     dot(d,main.up),-dot(d,main.dir)};
        bool pocket=std::abs(shoulder.x)<.57f && shoulder.y>-.51f && shoulder.y<.24f &&
            (shoulder.z>.025f || (shoulder.z>-.105f && shoulder.y>-.17f &&
                                  std::abs(shoulder.x)>.135f));
        const int phase=g.loadPhase;
        int capacity=id==5?6:1;
        if(const auto* extra=g.catalog?g.catalog->get(g.selectedId):nullptr)capacity=extra->capacity;
        if(!held) {
            pocketUsed=false;
            if(cycling && back && id!=5)send(64,o,pulses);
            cancel(g);return;
        }
        if(!pending && !g.spare && !pocketUsed && !cycling && !removing && pocket && g.reserve>0 &&
           (id<=4 || g.ammo<capacity)) {
            g.spare=true;g.twoHand=false;pocketUsed=true;
            pulses|=1<<o;
        }
        if(g.spare){
            used=true;
            // Keep a gap between the Touch rings. Approach the well from
            // below, or the open cylinder / rail / launcher from the side.
            const float reach=g.selectedId==56?.156f:id==7?.185f:id==6?.145f:.128f;
            bool available=id<=4 ? phase==1 : g.ammo<capacity;
            if(available && !pending && g.reserve && length(p-rig.port)<reach &&
                (g.selectedId==56 || g.selectedId==43 || (id!=1 && id!=3) || p.y<-.048f)){
                send(32,o,pulses);g.spare=false;
            }
            return;
        }
        // Pull a seated magazine out with the free grip. The AR2's
        // support handle is very close, so reserve that grip for support.
        if(g.selectedId==56 && phase==0 && pressed && !pending && length(p-rig.slide)<.15f){
            start=p;removing=true;used=true;
        }
        if(g.selectedId!=56 && pressed && !pending && phase==0 && (id==1 || id==3) &&
           p.y<-.049f && length(p-rig.port)<.105f){
            start=p;removing=true;used=true;
        }
        if(removing){
            used=true;
            if(phase || pending || length(p-start)>.29f){cancel(g);return;}
            g.extract=std::clamp((g.selectedId==56 ? start.z-p.z : start.y-p.y)/.085f,0.f,1.f);
            if(g.extract>=1.f){extracted=.085f;send(16,o,pulses);cancel(g);}
            return;
        }
        if(phase!=2 || !g.ammo || pending){
            cycling=back=false;g.pull=0;return;
        }
        // Permit keeping the supporting hand on the pump across a shot.
        if(!cycling && (pressed || (g.twoHand && id==5)) &&
           length(p-rig.slide)<(g.selectedId==56?.205f:id==5?.16f:.144f)){
            start=p;cycling=true;back=false;
            g.twoHand=false;used=true;
        }
        if(!cycling)return;
        used=true;
        Vec delta=p-start;
        if(length(delta)>.31f){cancel(g);return;}
        float travel=id==2?delta.x:delta.z;
        g.pull=std::clamp(travel/(g.selectedId==56?.085f:id==5?.0795f:id==3?.0533f:id==1?.0613f:.044f),0.f,1.f);
        if(!back && g.pull>=.92f){back=true;pulses|=1<<o;}
        if(back && (id==2 || g.pull<.25f)){
            send(64,o,pulses);cancel(g);
            if(id==5)g.twoHand=true;
        }
    }
    int buttons(GloveInfo& g,bool live,bool use,int trigger,int& pulses){
        bool press=use && !lastUse;
        lastUse=use;
        if(!live || g.spin!=0)return 8;
        if(press && g.hl2Weapon<=4){
            if(g.hl2Weapon==2 && g.loadPhase!=0)send(64,g.mainHand,pulses);
            else if(g.loadPhase!=1)send(16,g.mainHand,pulses);
        }
        if(pending)return 8|pending;
        return 8|((removing || cycling || g.spare)?0:trigger);
    }
};
struct EjectButton {
    int selected=0;
    bool armed=false,down=false,crouch=false;
    float age=0;
    bool update(int id,bool pressed,float dt){
        if(!id || id!=selected){*this={};selected=id;}
        if(!id)return false;
        if(!pressed){
            bool tap=down && age+dt<.24f;
            down=crouch=false;age=0;armed=true;
            return tap;
        }
        if(!armed)return false;
        if(down)age+=dt;
        down=true;crouch=age>=.24f;
        return false;
    }
};
struct Motion {
    EjectButton eject;
    bool altBlocked=true,dropSound=false,allowSecondary=false;
    float altAge=0,supportAge=0,altPulse=0,leverStart=0;
    bool leverDown=false,leverArmed=false;
    bool alternate(const VrFrame& f,bool live,float dt){
        allowSecondary=false;
        int o=1-info.mainHand;
        auto& hand=hands[o];
        supportAge=live && info.twoHand ? supportAge+std::min(dt,.032f):0.f;
        bool busy=!live || !hand.valid || hand.grab || (info.heldMask&(1<<o)) ||
            info.spare || loading.cycling || loading.removing ||
            (info.twoHand ? supportAge<.12f : (used[o] || f.hand[o].squeeze>.36f));
        if(busy){
            leverDown=leverArmed=false;
            altAge=altPulse=0;altBlocked=hand.trigger;
            return false;
        }
        altPulse=std::max(0.f,altPulse-dt);
        if(!hand.trigger){
            if(altAge>0 && altAge<.040f)altPulse=.05f;
            altAge=0;altBlocked=false;
        }else if(!altBlocked){
            altAge+=std::min(dt,.025f);
            if(info.twoHand || altAge>=.040f)altPulse=.04f;
        }
        // Grip is never a fire button. A lever must first be at rest, then
        // travel deliberately. Separate on/off thresholds suppress jitter.
        if(info.hl2Weapon==10 && info.twoHand){
            if(info.pull<.25f){leverArmed=true;leverDown=false;}
            if(leverArmed && info.pull>.85f){leverArmed=false;leverDown=true;}
        }else leverDown=leverArmed=false;
        allowSecondary=leverDown || altPulse>0;
        return allowSecondary;
    }
    bool manual=true;
    ManualLoad loading;
    Blink blink;
    GloveInfo info{};
    int hl2=0,hl2Buttons=0,reduxId=0,reduxAction=0;
    int eyeCm=185;
    bool spawnPanel=false;
    int upgrade=0;
    bool flat=false;
    TerminalInput terminal;
    int lastNotice=0;
    Punch punches[2]{};
    bool overlay=false,gunOverlay=false;
    Wheel wheel{};
    Hand hands[2]{};
    bool squeezed[2]{},used[2]{},seen[2]{},triggerBlock=true;
    bool previousTip=false,armed=false,swung=false,selected=false;
    int pulseMask=0,swordSide=0,supportFacing=1;
    unsigned selectId=0,swingId=0;
    Vec tip{},center{},lean{};
    float cool=0,selectionTime=0;
    bool centered=false;
    Motion(){info.slot=1;}
    void suspend() {
        for(int i=0;i<2;++i){
            punches[i].reset();
            squeezed[i]=used[i]=seen[i]=false; hands[i]={}; info.nearSlot[i]=0;
        }
        loading.cancel(info);loading={};info.loadPhase=0;
        eject={};info.spin=0;info.drop={};dropSound=false;altBlocked=true;altAge=supportAge=altPulse=0;
        blink.cancel();info.blinkState=0;
        info.twoHand=false; info.heldMask=0; wheel.reset(info);
        info.drawBlade=info.drawGun=false; info.bladeFraction=1.f; info.modeMask=info.modeCurrent=0;
        info.shotAge=10.f;
        info.health=info.armor=info.ammo=-1;
        info.ammoFraction=info.xpFraction=info.staminaFraction=0.f;
        info.totalXp=info.kills=-1;info.xpGain=0;info.xpAge=10;
        info.radarCount=0;
        info.skillPoints=info.terminal=info.achievementIndex=info.achievementStars=0;
        hl2=hl2Buttons=info.hl2Weapon=info.selectedId=info.reserve=0;
        info.reloadProgress=-1; info.arsenal=false;
        terminal={};
        triggerBlock=true; previousTip=armed=centered=false; swordSide=0; lean={};
    }
    void accept(const Feedback& msg) {
        info.drawBlade=overlay && msg.equipped==3 && msg.bladeHidden==1;
        info.drawGun=gunOverlay && msg.equipped>0 && msg.equipped<=2 && msg.gunHidden==1;
        info.bladeFraction=msg.bladeVisible*.001f;
        info.heldMask=msg.heldMask;
        info.modeMask=msg.modeMask;info.modeCurrent=msg.modeCurrent;
        info.health=msg.health;info.ammo=msg.ammo;info.armor=msg.armor;
        info.ammoFraction=msg.ammoFraction*.001f; info.xpFraction=msg.xpFraction*.001f;
        info.staminaFraction=msg.staminaFraction*.001f;
        if(msg.totalXp<0 || info.totalXp<0 || info.totalXp>msg.totalXp ||
           (msg.kills>=0 && msg.kills<info.kills)){
            info.xpAge=10;info.xpGain=0;
        }else if(msg.totalXp>info.totalXp){
            info.xpGain=(msg.totalXp-info.totalXp)+(info.xpAge<.42f?info.xpGain:0);
            info.xpAge=0;
        }
        info.totalXp=msg.totalXp;info.kills=msg.kills;
        info.radarCount=msg.radarCount;
        for(int i=0;i<msg.radarCount;i++)info.radar[i]=msg.radar[i];
        info.skillPoints=msg.skillPoints;
        info.terminal=msg.terminal;
        info.upgradeStatus=msg.upgrade==upgrade?msg.upgradeStatus:0;
        if(!msg.achievementIndex) {
            info.achievementIndex=0;
            lastNotice=msg.achievementSerial;
        } else if(msg.achievementSerial!=lastNotice) {
            lastNotice=msg.achievementSerial;
            info.achievementIndex=msg.achievementIndex;
            info.achievementStars=msg.achievementStars;
            info.achievementAge=0.f;
        }
        if(selectionTime>0 && !hl2 && msg.hl2 && msg.lastSelection!=selectId)return;
        if(info.selectedId==msg.hl2 && info.manualLoad && info.loadPhase!=1 && msg.loadPhase==1 &&
           (info.hl2Weapon==1 || info.hl2Weapon==3 || info.hl2Weapon==4)){
            info.drop={};info.drop.id=info.hl2Weapon;info.drop.extract=loading.extracted;
            loading.extracted=0;
        }
        if(info.selectedId!=msg.hl2) {
            info.spin=0;info.drop={};eject={};altBlocked=true;altAge=supportAge=altPulse=0;
            loading.cancel(info);loading={};
            info.twoHand=false; triggerBlock=true; previousTip=false;
            info.shotAge=10.f;
        }
        loading.ack(info,msg.loadPhase,msg.loadToken);
        info.selectedId=msg.hl2;
        info.hl2Weapon=info.catalog?info.catalog->model(msg.hl2):(msg.hl2<=13?msg.hl2:0);
        info.manualLoad=manual && !flat && manualFor(info.hl2Weapon,msg.hl2);
        info.reserve=msg.reserve;
        info.reloadProgress=msg.reload<0?-1.f:msg.reload*.001f;
        info.hl2Pitch=msg.pitch*.01f; info.hl2Yaw=msg.yaw*.01f;
        if(info.hl2Weapon) {
            info.drawBlade=msg.hl2==9 || msg.hl2==12;
            info.drawGun=!info.drawBlade;
            info.slot=info.drawBlade?3:1;
            return;
        }
        if(msg.equipped>=0 && (msg.lastSelection==selectId || selectionTime<=0)) {
            if(info.slot!=msg.equipped) {
                info.slot=msg.equipped;
                info.twoHand=false;
                triggerBlock=true;
                previousTip=false;
            }
        }
    }
    static int holster(Vec v,float height){
        Vec slots[3]={{.24f,-height,-.02f},{-.24f,-height,-.02f},{0,-.08f,.16f}};
        float best=1;
        int found=0;
        for(int i=0;i<3;++i) {
            Vec delta=v-slots[i];
            if(i<2){
                if(std::abs(v.x)<.09f || v.y>-.36f)continue;
                delta.y*=.76f;delta.z*=.86f;
            }else{
                if(v.z<-.06f || v.y<-.31f)continue;
                delta.x*=.57f;
            }
            float score=length(delta)/(i==2?.245f:.222f);
            if(score<best){best=score;found=i+1;}
        }
        return found;
    }
    void update(const VrFrame& f,float dt,bool interactive,float hipDrop=.69f,float leanLimit=.28f){
        info.shotAge=std::min(info.shotAge+dt,10.f);
        dropSound=false;
        auto& mag=info.drop;
        if(mag.id){
            const auto& hand=f.hand[info.mainHand];
            if(!mag.release.ok && hand.grip.ok){
                mag.release=hand.aim.ok?hand.aim:hand.grip;
                for(int i=0;i<3;i++)mag.release.p[i]=hand.grip.p[i];
                float height=std::clamp(hand.grip.p[1]-f.head.p[1]+1.55f,.15f,2.4f);
                float vy=rotate(mag.release,{0,-.8f,0}).y;
                mag.land=(vy+std::sqrt(vy*vy+19.62f*height))/9.81f;
            }else if(mag.release.ok){
                mag.age+=dt;
                if(mag.age>=mag.land){mag={};dropSound=true;}
            }else mag={};
        }
        info.xpAge=std::min(10.f,info.xpAge+dt);
        if(info.achievementIndex) info.achievementAge+=dt;
        selected=swung=false;pulseMask=0;
        info.hipDrop=hipDrop;
        info.body=interactive && !flat;
        float speed=std::min(1.f,std::hypot(f.hand[0].sx,f.hand[0].sy));
        info.eyeHeight=eyeCm*.01f;
        info.walkX+=(f.hand[0].sx-info.walkX)*std::min(1.f,dt*11.f);
        info.walkZ+=(f.hand[0].sy-info.walkZ)*std::min(1.f,dt*11.f);
        info.walk+=(speed-info.walk)*std::min(1.f,dt*11.f);
        info.stride=std::fmod(info.stride+dt*info.walk*9.5f,6.2831853f);
        cool=std::max(0.f,cool-dt);
        selectionTime=std::max(0.f,selectionTime-dt);
        if(!f.head.ok || !sane(xyz(f.head))) {suspend();return;}
        const Angles a=angles(f.head);
        if(!centered){center=xyz(f.head);centered=true;}
        Vec delta=xyz(f.head)-center;
        const float radius=length(delta);
        if(radius>1.3f){center=xyz(f.head);delta={};}
        else if(radius>leanLimit) delta=delta*(leanLimit/radius);
        lean=camera(f.head,delta,a.roll);
        float facing=beltYaw(f.head),c=std::cos(facing),s=std::sin(facing);
        bool press[2]{};
        for(int i=0;i<2;++i){
            const auto& src=f.hand[i];
            Hand& h=hands[i];
            const bool prev=h.trigger;
            h={};
            info.nearSlot[i]=0;
            if(!src.grip.ok || !sane(xyz(src.grip))) {
                seen[i]=squeezed[i]=used[i]=false;
                if(info.mainHand==i) triggerBlock=true;
                continue;
            }
            Vec d=xyz(src.grip)-xyz(f.head);
            if(length(d)>2){seen[i]=false; continue;}
            h.valid=true;
            h.pos=camera(f.head,d,a.roll);
            const auto& pose=src.aim.ok?src.aim:src.grip;
            h.dir=unit(camera(f.head,rotate(pose,{0,0,-1}),a.roll));
            h.up=unit(camera(f.head,rotate(pose,{0,1,0}),a.roll),{0,1,0});
            h.trigger=button(src.trigger,prev);
            if(interactive && (!info.hl2Weapon || i==info.mainHand)){
                int slot=holster({c*d.x+s*d.z,d.y,-s*d.x+c*d.z},hipDrop);
                info.nearSlot[i]=slot;
            }
            bool next=button(src.squeeze,squeezed[i]);
            press[i]=next && !squeezed[i] && seen[i];
            if(!seen[i] && next) used[i]=true; // no phantom draw when tracking returns
            if(!next) used[i]=false;
            squeezed[i]=next; seen[i]=true;
        }
        if(interactive && !wheel.down && !wheel.waitCenter && !info.wheel && !blink.aiming){
            for(int i=0;i<2;++i) {
                int slot=info.nearSlot[i];
                if(!press[i] || !slot || (info.heldMask&(1<<i))) continue;
                if(i!=info.mainHand && hands[info.mainHand].valid && info.slot &&
                   length(hands[i].pos-hands[info.mainHand].pos)<.20f)continue;
                bool custom=info.hl2Weapon!=0;
                if(custom){
                    hl2=hl2Buttons=info.selectedId=info.hl2Weapon=0;
                    loading.cancel(info);loading={};info.spin=0;info.drop={};
                    info.manualLoad=false;info.loadPhase=0;
                }
                info.slot=!custom && info.slot==slot && info.mainHand==i?0:slot;
                info.drawBlade=info.drawGun=false;
                info.modeMask=0; info.modeCurrent=0;
                info.mainHand=i;
                ++selectId; selectionTime=1.6f;
                used[i]=true; triggerBlock=true; selected=true;
                pulseMask|=1<<i;
                info.twoHand=false;
                previousTip=armed=false;
                break;
            }
        }
        const int m=info.mainHand,o=1-m;
        Hand &primary=hands[m], &other=hands[o];
        // sword_energetic spans -0.24 .. +0.88 m along model +Y. Keep
        // each fist 5 cm inside the handle, with its midpoint between them.
        constexpr float halfGrip=.12f, bladeLength=.88f, margin=.05f;
        constexpr float maxGap=2*(halfGrip-margin);
        float guard=halfGrip;
        int side=0;
        if(!interactive || !primary.valid || !other.valid || !info.slot ||
           !squeezed[o] || (info.heldMask&(1<<o))) info.twoHand=false;
        Vec off=xyz(f.hand[o].grip)-xyz(f.head);
        loading.move(info,primary,other,{c*off.x+s*off.z,off.y,-s*off.x+c*off.z},
            interactive && manual && !flat && !info.wheel && !blink.aiming && hl2==info.selectedId,
            press[o],squeezed[o],used[o],pulseMask,dt);
        if(info.slot==3 && primary.valid) {
            // The blade extends from the hand along grip -Z (Dimobox vrplay).
            primary.dir=unit(camera(f.head,rotate(f.hand[m].grip,{0,0,-1}),a.roll));
            primary.up=unit(camera(f.head,rotate(f.hand[m].grip,{0,1,0}),a.roll),{0,1,0});
        }
        if(interactive && primary.valid && other.valid && info.slot && !(info.heldMask&(1<<o))){
            Vec span=other.pos-primary.pos;
            float distance=length(span);
            bool sword=info.slot==3;
            float k=dot(span,primary.dir);
            float along=std::clamp(k,-halfGrip,halfGrip);
            // The stun baton only has space for one fist. The crowbar
            // supports a second grip on either side of the main hand.
            bool fits=info.hl2Weapon!=12 && distance>.05f && distance<=maxGap+.00001f;
            const auto front=frontGrip(info.slot,info.hl2Weapon,info.selectedId);
            bool pistol=info.hl2Weapon==1 || info.hl2Weapon==2;
            float frontDistance=length(span-front.offset(primary.dir,primary.up,m));
            float snap=info.hl2Weapon?std::min(.14f,front.reach*.62f):.185f;
            float limit=info.hl2Weapon?front.reach+.165f:.565f;
            if(!selected && !wheel.down && press[o] && !used[o] &&
               (sword ? (fits && length(span-primary.dir*along)<.13f)
                      : pistol ? (distance>.045f && distance<.193f && k>-.075f && !info.loadPhase && !info.spare)
                      : front.lateral ? frontDistance<.103f
                      : (front.reach>0 && k>.12f && frontDistance<snap))) {
                if(front.lateral){
                    leverStart=k;leverDown=leverArmed=false;supportAge=0;
                }
                info.twoHand=true;used[o]=true;pulseMask|=1<<o;
            }
            if(sword ? !fits : pistol ? (distance>.26f || info.spare || info.loadPhase!=0) : front.lateral ? frontDistance>.175f
                    : (!front.reach || distance>limit || distance<.11f || k<-.04f)) info.twoHand=false;
            if(info.twoHand && sword) {
                // Choose the end once per squeeze. Twisting the controller
                // past perpendicular must not flip the blade mid-swing.
                side=swordSide ? swordSide : (k<0 ? -1 : 1);
                Vec right=cross(primary.dir,primary.up);
                primary.dir=unit(span)*float(side);
                if(!swordSide){
                    const Vec supportForward=camera(f.head,rotate(f.hand[o].grip,{0,0,-1}),a.roll);
                    supportFacing=dot(primary.dir,supportForward)<0?-1:1;
                }
                Vec up=primary.up-primary.dir*dot(primary.up,primary.dir);
                primary.up=unit(up,unit(cross(right,primary.dir),{0,1,0}));
                guard+=.5f*std::clamp(dot(span,primary.dir),-maxGap,maxGap);
            } else if(info.twoHand && front.lateral) {
                // A side-mounted lever must not steer the beam toward the
                // support hand or count mere proximity as a pull.
                info.pull=std::clamp((leverStart-k-.014f)/.050f,0.f,1.f);
                if(leverArmed && info.pull>.85f)pulseMask|=1<<o;
            } else if(info.twoHand && !pistol) {
                // Point the actual foregrip at the palm. Account for the
                // small vertical offset of the grip on the model.
                Vec alongHands=unit(span);
                Vec right=unit(cross(alongHands,primary.up),cross(primary.dir,primary.up));
                Vec above=unit(cross(right,alongHands),primary.up);
                float tilt=front.height/front.reach;
                primary.dir=unit(alongHands-above*tilt);
                primary.up=unit(cross(right,primary.dir),above);
            }
        }
        for(int i=0;i<2;++i) {
            Hand &h=hands[i];
            h.grab=interactive && h.valid && squeezed[i] && !used[i] &&
                (!info.slot || (i!=m && !info.twoHand));
            h.fist=h.grab && h.trigger;
            // Room-space knuckles are independent of stick turns and head motion.
            const auto& grip=f.hand[i].grip;
            punches[i].sample(h.fist && !wheel.down && !(info.heldMask&(1<<i)),
                xyz(grip)+rotate(grip,{0,0,-.04f}),dt);
        }
        if(!primary.valid || info.nearSlot[m] || selected || wheel.down || wheel.waitCenter || wheel.confirmed) triggerBlock=true;
        else if(!primary.trigger && !other.trigger) triggerBlock=false;
        if(side!=swordSide) previousTip=armed=false;
        swordSide=side;
        if(interactive && info.slot==3 && primary.valid && !info.nearSlot[m]) {
            Vec blade=rotate(f.head,unroll(primary.dir,-a.roll));
            // Unlike the sliding katana, both HVA tools stay fixed on
            // the main grip. Use the actual shaft length for swing speed.
            float reach=info.hl2Weapon==9?.5243f:info.hl2Weapon==12?.4346f:guard+bladeLength;
            Vec now=xyz(f.hand[m].grip)+blade*reach;
            if(info.hl2Weapon==9)now=now-rotate(f.head,unroll(primary.up,-a.roll))*.16256f;
            if(previousTip && dt>.0002f && dt<.085f) {
                float speed=length(now-tip)/dt;
                if(speed<1.6f) armed=true;
                if(armed && cool<=0 && speed>3.1f && speed<23.f) {
                    ++swingId; swung=true;cool=.30f;armed=false;
                }
            }
            tip=now; previousTip=true;
        } else previousTip=armed=false;
    }
    // Align the palm hollow with the actual grip. The tracked hand remains
    // authoritative for the weapon centre, while the forehand follows the
    // model's fixed handle instead of floating above it.
    void fitToGun(VrFrame& frame) const {
        int m=info.mainHand,o=1-m;
        if(!info.drawGun || (info.slot!=1 && info.slot!=2) ||
           !frame.head.ok || !frame.hand[m].grip.ok || !hands[m].valid) return;
        float roll=angles(frame.head).roll;
        Vec f=unit(rotate(frame.head,unroll(hands[m].dir,-roll)));
        Vec u=unit(rotate(frame.head,unroll(hands[m].up,-roll)),{0,1,0});
        Vec r=unit(cross(f,u),{1,0,0});
        u=unit(cross(r,f),u);
        Vec p=xyz(frame.hand[m].grip);
        // Apply the impulse to the visual rig only. Never move the headset.
        const int id=info.hl2Weapon;
        if(info.shotAge<.28f && id>=0 && id<=7){
            constexpr float strength[]={.68f,.70f,1.26f,.39f,.54f,1.1f,.42f,.92f};
            float age=info.shotAge;
            float kick=1.16f*strength[id]*(info.twoHand?.60f:1.f)*std::min(1.f,(age+.004f)/.019f)
                      *std::exp(-std::max(0.f,age-.015f)*19.f)*(1.f-age/.28f);
            float a=.136f*kick;
            p=p-f*(.041f*kick)+u*(.007f*kick);
            f=f*std::cos(a)+u*std::sin(a);
            u=cross(r,f);
        }
        frame.hand[m].aim=basis(p,f,u);
        float rake=info.hl2Weapon==8 || info.hl2Weapon==11 || info.hl2Weapon==13 ? 0.f:.13f;
        frame.hand[m].grip=basis(p,u+f*rake,u*rake-f);
        if(info.hl2Weapon && !rake) frame.hand[m].trigger=1.f; // wrap index around item
        const auto front=frontGrip(info.slot,info.hl2Weapon,info.selectedId);
        const bool pump=id==5 && loading.cycling;
        if((id==1 || id==2) && info.twoHand && frame.hand[o].grip.ok){
            Vec side=r*(o?1.f:-1.f);
            frame.hand[o].grip=basis(p+side*.045f+f*.034f-u*.018f,u+f*.24f,side*.62f-f*.78f);
        }else if((info.twoHand || pump) && front.reach && frame.hand[o].grip.ok) {
            Vec point=p+front.offset(f,u,m,info.pull);
            if(front.lateral){
                Vec side=r*(o?1.f:-1.f);
                float angle=.5f*info.pull;
                frame.hand[o].grip=basis(point,side*std::cos(angle)-f*std::sin(angle),u*(-1.f)-f*.52f);
                return;
            }
            if(pump)point=point-f*(info.pull*.0795f);
            Vec down=r*(o?.72f:-.72f)-u*.69f;
            Vec wrist=r*(o?.76f:-.76f)-f*.65f;
            if(id==5){
                // Palm cups the underside, fingers run across the tube.
                Vec side=r*(o?1.f:-1.f);
                frame.hand[o].grip=basis(point-u*.012f+side*.004f+f*.025f,f,side*.92f-u*.39f);
            }else frame.hand[o].grip=front.vertical?basis(point,u,wrist):basis(point,f,down);
        }
    }
    // Fit both fist axes to the same straight hilt as the Redux weapon.
    // Apply after input sampling only. Keep the two grip positions and roll.
    void fitToHandle(VrFrame& frame) const {
        if(info.slot!=3 || !info.twoHand || !swordSide || !frame.head.ok) return;
        const auto axis=rotate(frame.head,unroll(hands[info.mainHand].dir,-angles(frame.head).roll));
        for(int i=0;i<2;++i){
            VrPose& p=frame.hand[i].grip;
            if(!p.ok) continue;
            Vec local=rotate(p,axis*(i==info.mainHand?1.f:float(supportFacing)),true);
            // Shortest rotation from local -Z. At 180 degrees choose local up.
            Vec v{local.y,-local.x,0};
            float w=1-local.z;
            float norm=std::sqrt(dot(v,v)+w*w);
            if(norm<.0001f) {v={0,1,0};w=0;} else {v=v*(1/norm);w/=norm;}
            Vec q{p.q[0],p.q[1],p.q[2]};
            Vec out=q*w+v*p.q[3]+cross(q,v);
            p.q[0]=out.x;p.q[1]=out.y;p.q[2]=out.z;p.q[3]=p.q[3]*w-dot(q,v);
        }
    }
    int encode(char *dst,size_t cap,unsigned seq,bool enabled,float yaw,float pitch,bool aim,Vec ray) const {
        // Decimal, no script evaluation. Basis on the wire is Redux +Y forward, +Z up.
        int n=std::snprintf(dst,cap,"%u %d %.4f %.4f %d %.5f %.5f %.5f %d %d %d %u %u",
            seq,int(enabled),yaw,pitch,int(aim),ray.x,-ray.z,ray.y,
            info.slot,info.mainHand,int(info.twoHand),selectId,swingId);
        for(auto& h:hands){
            if(n<=0||size_t(n)>=cap) return -1;
            int k=std::snprintf(dst+n,cap-n," %d %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f",
                (blink.aiming || blink.confirm>0 || blink.lockTrigger ? h.bits()&1 :
                    (&h!=&hands[info.mainHand] && !h.grab && info.slot ? (h.bits()&7)|(allowSecondary?8:0) : h.bits())),h.pos.x,-h.pos.z,h.pos.y,h.dir.x,-h.dir.z,h.dir.y,h.up.x,-h.up.z,h.up.y);
            if(k<0) return -1;
            n+=k;
        }
        if(n<=0 || size_t(n)>=cap) return -1;
        int k=std::snprintf(dst+n,cap-n," %.5f %.5f %.5f %u %d %d %d %u %u %d %d %d %d %d %d %d %d %d",lean.x,-lean.z,lean.y,
                            wheel.modeId,wheel.modeChoice,wheel.modeSlot,int(overlay),punches[0].id,punches[1].id,int(gunOverlay),
                            enabled ? terminal.button : 0,enabled ? hl2 : 0,enabled ? (hl2Buttons|((manual && !flat && manualFor(info.catalog?info.catalog->model(hl2):hl2,hl2))?8:0)) : 0,int(flat),reduxId,reduxAction,
                            flat?169:eyeCm,flat?100:0);
        if(k<=0 || size_t(n+k)>=cap)return -1;
        n+=k;
        Vec offset=info.laserOffset;
        if(enabled && flat && (info.sandboxTool==1 || info.sandboxTool==2)){
            if(size_t(n)+2>=cap)return -1;
            dst[n++]=' ';dst[n++]=char('3'+info.sandboxTool);dst[n]=0;
        }else if(enabled && !flat && upgrade>0 && upgrade<=45){
            k=std::snprintf(dst+n,cap-n," 2 %d",upgrade);
            if(k<=0 || size_t(n+k)>=cap)return -1;
            n+=k;
        }else if(enabled && !flat && (spawnPanel || (info.arsenal && info.wheel))){
            if(size_t(n)+2>=cap)return -1;
            dst[n++]=' ';dst[n++]='1';dst[n]=0;
        }else if(enabled && !flat && (blink.aiming || blink.confirm>0)){
            k=std::snprintf(dst+n,cap-n," 3 %d %d %.5f %.5f %.5f %.5f %.5f %.5f",
                blink.id,int(!blink.aiming),blink.pos.x,-blink.pos.z,blink.pos.y,blink.dir.x,-blink.dir.z,blink.dir.y);
            if(k<=0 || size_t(n+k)>=cap)return -1;
            n+=k;
        }else if(enabled && !flat && offset.z<-.01f){
            k=std::snprintf(dst+n,cap-n," %.5f %.5f %.5f",offset.x,-offset.z,offset.y);
            if(k<=0 || size_t(n+k)>=cap)return -1;
            n+=k;
        }
        return n;
    }
};
} // namespace motion

