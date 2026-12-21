#pragma once
#include "gloves.hpp"
#include "tracking.hpp"

// Draw in the existing hand pass with its VS b0 camera and depth buffer.
// Flat mode draws the complete local viewmodel. XR keeps only the weapon.
class Hl2Models {
public:
    Hl2Models();
    ~Hl2Models();
    bool init(ID3D11Device*,const char* archives);
    bool loadIW5(ID3D11Device*,const char* dir);
    bool loadRigs(ID3D11Device*,const char* dir);
    bool has(int id) const;
    bool hasTool(int tool) const;
    static float muzzle(int id);
    static tracking::Vec laserOffset(int id);
    void draw(ID3D11DeviceContext*,const VrFrame&,const GloveInfo&,bool srgb,class Hero* flatHands=nullptr);
private:
    struct State;
    std::unique_ptr<State> state_;
};
