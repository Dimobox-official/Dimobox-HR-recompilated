#pragma once

#include <d3d11.h>
#include <memory>
#include "tracking.hpp"

struct EyeView {
    float left, right, up, down;  // OpenXR angles, radians
    float shift;                 // signed IPD / 64 mm, positive on the left
    float vfov;                  // source vertical field of view, degrees
    float roll;                  // radians, positive counterclockwise in Y-up
    bool menu;
    float cursorX = -1, cursorY = -1; // source UV, negative hides the pointer
    float hands[2][4]{}; // view-space tangent XY, angular radius, pressure
    tracking::MenuEye panel{};
    bool spawn=false;
    bool cinema=false;
    bool mirror=false;
    int mirrorSide=-1;
    bool deathView=false;
    bool glassPass=false;
    float sight[3][4]{}; // lens centre and the barrel and right axes, in eye space
    void opticView(int kind,tracking::Vec centre,tracking::Vec axis,tracking::Vec horizontal,float radius) {
        if(kind<1||kind>4||axis.z>-.25f||centre.z>-.055f)return;
        float rows[3][4]={{centre.x,centre.y,centre.z,6},{axis.x,axis.y,axis.z,float(kind)},
                          {horizontal.x,horizontal.y,horizontal.z,radius}};
        for(int i=0;i<3;i++)for(int j=0;j<4;j++)sight[i][j]=rows[i][j];
    }
    void setSight(const VrPose& eye,const VrPose& grip,const VrPose& aim,int id,bool rightHand){
        if(!eye.ok || !grip.ok || !aim.ok || (id!=3 && id!=6))return;
        auto at=tracking::relativePosition(eye,grip);
        auto local=[&](tracking::Vec v){return tracking::rotate(eye,tracking::rotate(aim,v),true);};
        auto centre=local(id==3?tracking::Vec{0,.1391f,.04259f}:
            tracking::Vec{rightHand?.00165f:-.00165f,.1575f,.10348f});
        auto axis=local({0,0,-1}),right=local({1,0,0});
        if(axis.z>-.25f || at.z+centre.z>-.055f)return;
        sight[0][0]=at.x+centre.x;sight[0][1]=at.y+centre.y;sight[0][2]=at.z+centre.z;
        sight[0][3]=float(id);
        sight[1][0]=axis.x;sight[1][1]=axis.y;sight[1][2]=axis.z;
        sight[2][0]=right.x;sight[2][1]=right.y;sight[2][2]=right.z;
    }
};

// Use from the D3D11 presentation thread. Capture once before drawing both eyes.
class Stereo {
public:
    Stereo();
    ~Stereo();
    Stereo(const Stereo&) = delete;
    Stereo& operator=(const Stereo&) = delete;
    bool init(ID3D11Device*);
    bool capture(ID3D11Texture2D* color, ID3D11ShaderResourceView* depth);
    bool draw(ID3D11Texture2D* dest, DXGI_FORMAT format, const EyeView& eye);
    ID3D11Texture2D* spawnSurface();
    void mirrorTarget(ID3D11Texture2D* target,bool pair=false){ monitor_=target;pair_=pair; }
    bool mirrorPair()const{return pair_;}
    bool mirrorEye(ID3D11Texture2D* eye,DXGI_FORMAT format,int side=-1);
    bool updateFlatLight();
    ID3D11ShaderResourceView* sceneLight() const;
    bool hasDepth() const;
    void shutdown();

private:
    bool pair_=false;
    ID3D11Texture2D* monitor_=nullptr; // borrowed only during Headset::end
    struct State;
    std::unique_ptr<State> state_;
};

