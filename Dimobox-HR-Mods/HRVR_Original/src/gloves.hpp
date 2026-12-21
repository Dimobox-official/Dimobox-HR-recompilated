#pragma once
#include <d3d11.h>
#include <memory>
#include <cstdint>
#include "vr.h"
#include "tracking.hpp"
#include "weapon_catalog.hpp"

struct VrGunRig {
    tracking::Vec tip{},port{},slide{},front{};
    bool ready=false;
};
inline VrGunRig vrRigs[12]{},mwRigs[iw5::size]{};
inline const VrGunRig& weaponRig(int model,int id){
    if(iw5::valid(id) && iw5::ready)return mwRigs[id-iw5::first];
    return vrRigs[(model>=0 && model<12)?model:0];
}
inline bool manualFor(int model,int id){return model>=1 && model<=7 && weaponRig(model,id).ready;}
inline bool manualRig(int id){return id>=1 && id<=7 && vrRigs[id].ready;}

inline tracking::Vec rails[iw5::size][5]{};
inline tracking::Vec railPosition(int model,int id,int type){
    if(iw5::valid(id)&&type>=1&&type<=5)return rails[id-iw5::first][type-1];
    const float top=model==1?.065f:id==39?.159f:id==34?.077f:.118f;
    return {0,type==5?top-.061f:top,model==1?.018f:type==5?-.145f:-.068f};
}
inline tracking::Vec lensPosition(int model,int id,int type){
    const float height[]={0,.029f,.038f,.034f,.025f};
    const float depth[]={0,.029f,.019f,.081f,.054f};
    auto p=railPosition(model,id,type);
    p.y+=height[type];p.z+=depth[type];return p;
}

struct DroppedMag {
    VrPose release{};
    float age=0,land=0,extract=0;
    int id=0;
};
struct GloveInfo {
    DroppedMag drop{};
    int loadPhase=0;
    bool spare=false,manualLoad=false;
    float pull=0,extract=0,spin=0;
    int health = -1, armor = -1, ammo = -1, slot = 0, mainHand = 1;
    bool twoHand = false;
    ID3D11ShaderResourceView* sceneLight=nullptr;
    bool body=false;
    float walk=0,stride=0,eyeHeight=1.85f,walkX=0,walkZ=0;
    int heldMask = 0;
    int nearSlot[2]{};
    float hipDrop = .69f;
    float bladeFraction = 1.f;
    bool drawBlade = false;
    float shotAge = 10.f;
    bool drawGun = false;
    bool wheel = false, english = false;
    int modeMask = 0, modeCurrent = 0, modeSelected = 0;
    float ammoFraction = 0.f, xpFraction = 0.f, staminaFraction = 1.f;
    int radarCount=0, radar[16]{};
    int skillPoints = 0;
    int totalXp=-1, kills=-1, xpGain=0;
    float xpAge=10, sprint=0;
    uint64_t hudTimeMs = 0;
    int achievementIndex = 0, achievementStars = 0;
    float achievementAge = 0.f;
    int terminal = 0;
    int upgrade=0,upgradeStatus=0;
    int sandboxTool = 0, hl2Weapon = 0, selectedId = 0;
    const WeaponCatalog* catalog = nullptr;
    bool flat = false, arsenal = false;
    int optic=0, arsenalPage=0;
    bool sensor=false, zoom=false;
    int highlighted = 0, reserve = 0;
    float reloadProgress = -1.f, hl2Speed = 0.f, hl2Yaw = 0.f, hl2Pitch = 0.f;
    tracking::Vec laserOffset{};
    float laserLength=0.f;
    tracking::Vec menuBeamStart{},menuBeamEnd{};
    int pointingHand=-1;
    int blinkState=0;
    tracking::Vec blinkTarget{},blinkOrigin{},blinkDir{};
};

// Render after the scene has been projected into an XR eye. No compositor
// resource is retained after this call and no color is cleared.
class Gloves {
public:
    Gloves();
    ~Gloves();
    Gloves(const Gloves&) = delete;
    Gloves& operator=(const Gloves&) = delete;
    bool init(ID3D11Device* device,const char* archives=".",bool flatOnly=false);
    bool hasHero() const;
    bool hasKatana() const;
    bool hasFirearms() const;
    bool hasHl2() const;
    bool hasPhysgun() const;
    bool draw(ID3D11Texture2D* dest, DXGI_FORMAT fmt, const VrFrame& f, int eye, const GloveInfo& info);
    void shutdown();
private:
    struct State;
    std::unique_ptr<State> state_;
};
