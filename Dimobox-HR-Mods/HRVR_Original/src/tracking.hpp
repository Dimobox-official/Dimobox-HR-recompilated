#pragma once
#include "vr.h"
#include <cmath>
#include <algorithm>
namespace tracking {
// Session focus belongs to OpenXR. Desktop focus controls only Win32 input.
struct InputFocus {
    bool tracked,desktop;
    static InputFocus frame(bool xrFocus,bool rendering,bool gameWindow) {
        return {xrFocus && rendering, xrFocus && rendering && gameWindow};
    }
};
constexpr float deg=57.29577951308232f;
struct Vec { float x=0,y=0,z=0; };
inline Vec cross(Vec a, Vec b) {
    return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
// vrplay.inc vrQRot, using the original port's OpenXR coordinate convention.
inline Vec rotate(const VrPose& p, Vec v, bool inverse=false) {
    Vec q{p.q[0],p.q[1],p.q[2]};
    Vec t=cross(q,v), u=cross(q,t);
    float w=inverse?-p.q[3]:p.q[3];
    return {v.x+2*(t.x*w+u.x),v.y+2*(t.y*w+u.y),v.z+2*(t.z*w+u.z)};
}
struct Angles { float yaw,pitch,roll; };
inline Angles angles(const VrPose& p) {
    const Vec forward=rotate(p,{0,0,-1});
    const Vec right=rotate(p,{1,0,0}), up=rotate(p,{0,1,0});
    return {std::atan2(forward.x,-forward.z)*deg,
            std::asin(std::clamp(forward.y,-1.f,1.f))*deg,std::atan2(right.y,up.y)};
}
// Use both horizontal axes. The projected forward axis alone vanishes
// when looking straight down at the holsters.
inline float beltYaw(const VrPose& p){
    Vec r=rotate(p,{1,0,0}),f=rotate(p,{0,0,-1});
    return std::atan2(r.z+f.x,r.x-f.z);
}
inline Vec unroll(Vec ray,float roll) {
    const float s=std::sin(roll),c=std::cos(roll);
    return {c*ray.x-s*ray.y,s*ray.x+c*ray.y,ray.z};
}
inline Vec relativePosition(const VrPose& from,const VrPose& to) {
    return rotate(from,{to.p[0]-from.p[0],to.p[1]-from.p[1],to.p[2]-from.p[2]},true);
}
constexpr float menuDistance=1.6f;
constexpr float cinemaDistance=2.4f,cinemaHalfWidth=1.3f/cinemaDistance;
inline float menuHalfWidth(float aspect,bool spawn=false) {
    // The spawn panel occupies a centered 16:9 canvas; the rest of the
    // ultrawide desktop is an empty margin. Keep the buttons the same size.
    return spawn ? .59f*std::max(aspect,16.f/9.f) : std::min(.80f,.72f*aspect);
}

// For each eye the shader transforms (tanX,tanY,1) into a ray in the
// menu's reference frame. The fourth components hold the eye offset as
// a fraction of the viewing distance. The near side of the panel is +Z.
struct MenuEye {
    float basis[3][4]{};
    bool active=false;
};
struct MenuPlane {
    VrPose anchor{};
    bool cinema=false;
    float distance() const {return cinema?cinemaDistance:menuDistance;}
    void update(bool visible,bool recenter,const VrPose& head,bool movie=false) {
        const bool changed=cinema!=movie;
        cinema=movie;
        if(!visible || !head.ok) anchor={};
        else if(!anchor.ok || recenter || changed) {
            anchor=head;
            if(cinema) {
                const float yaw=angles(head).yaw*(-.5f/deg);
                anchor.q[0]=anchor.q[2]=0;
                anchor.q[1]=std::sin(yaw);
                anchor.q[3]=std::cos(yaw);
            }
        }
    }
    MenuEye forEye(const VrPose& eye) const {
        if(!anchor.ok || !eye.ok) return {};
        auto axis=[&](Vec v){ return rotate(anchor,rotate(eye,v),true); };
        const Vec x=axis({1,0,0}),y=axis({0,1,0}),forward=axis({0,0,-1});
        const Vec offset=relativePosition(anchor,eye);
        return {{{x.x,x.y,x.z,offset.x/distance()},
                 {y.x,y.y,y.z,offset.y/distance()},
                 {forward.x,forward.y,forward.z,offset.z/distance()}},true};
    }
};
// Intersect the Touch ray, including its tracked origin, with the same
// plane sampled by each eye. Gameplay still uses the current camera frame.
inline Vec pointerRay(const VrPose& reference,const VrPose& aim,bool menu,float roll,float distance=menuDistance) {
    Vec ray=rotate(reference,rotate(aim,{0,0,-1}),true);
    if(!menu) return unroll(ray,roll);
    if(ray.z>=-.001f) return {};
    Vec origin=relativePosition(reference,aim);
    const float t=(-distance-origin.z)/ray.z;
    if(t<=0) return {};
    return {origin.x+t*ray.x,origin.y+t*ray.y,-distance};
}
inline void marker(const VrPose& eye,const VrHand& hand,float out[4]) {
    out[0]=out[1]=out[2]=out[3]=0;
    if(!eye.ok || !hand.grip.ok) return;
    Vec pos=relativePosition(eye,hand.grip);
    if(pos.z>-.10f) return;
    out[0]=pos.x/-pos.z; out[1]=pos.y/-pos.z;
    out[2]=std::clamp(.015f/-pos.z,.010f,.050f);
    out[3]=std::clamp(std::max(hand.squeeze,hand.trigger),0.f,1.f);
}
inline bool project(Vec ray, float aspect,float vfov,bool menu,float &x,float &y,bool spawn=false,bool cinema=false) {
    if(ray.z>=-.001f || aspect<=0) return false;
    const float hx=cinema?cinemaHalfWidth:menu?menuHalfWidth(aspect,spawn):aspect*std::tan(vfov/(2*deg));
    float u=.5f-.5f*ray.x/(hx*ray.z),v=.5f+.5f*ray.y*aspect/(hx*ray.z);
    if(!(u>=0&&u<=1&&v>=0&&v<=1)) return false;
    x=u;y=v;
    return true;
}
inline float separation(const VrFrame& f) {
    float sq=0;
    for(int k=0;k<3;++k) {
        float d=f.eye[0].p[k]-f.eye[1].p[k];
        sq+=d*d;
    }
    const float dist=std::sqrt(sq);
    return dist>=.04f && dist<=.09f ? dist/.064f : 1.f;
}
struct Turn {
    float lastYaw=0, yaw=0;
    bool latched=false;
    void reset(float rawYaw) { lastYaw=rawYaw; yaw=0; latched=false; }
    float advance(float rawYaw,float stick,bool smooth,float dt,float snap) {
        float delta=std::remainder(rawYaw-lastYaw,360.f);
        lastYaw=rawYaw;
        if(std::abs(stick)<.35f) latched=false;
        if(smooth) {
            float strength=std::clamp((std::abs(stick)-.2f)/.8f,0.f,1.f);
            delta+=std::copysign(strength*120.f*std::clamp(dt,0.f,.05f),stick);
        } else if(!latched && std::abs(stick)>.7f) {
            latched=true;
            delta+=std::copysign(snap,stick);
        }
        yaw=std::remainder(yaw+delta,360.f);
        return delta;
    }
};
inline bool button(float value,bool held) { return value>(held?.35f:.60f); }

// L3 toggles once per press. Preserve short X for use/reload even though
// holding the same button can open the browser. Consume X until release.
struct ArenaInput {
    unsigned long long since=0,tapUntil=0;
    bool stick=false,x=false,latched=false,wasPanel=false;
    bool blockClick=false,blockAccept=false,blockBack=false,blockMove=false;
    bool toggle=false,use=false;
    void update(bool arena,bool open,const VrHand& l,const VrHand& r,unsigned long long now) {
        toggle=arena && l.click && !stick;
        stick=l.click;
        if(!arena) {
            since=tapUntil=0;
            latched=wasPanel=blockClick=blockAccept=blockBack=blockMove=false;
            x=use=l.b1;
            return;
        }
        if(l.b1 && !x) {since=now;latched=false;}
        if(l.b1 && since && !latched && (open || now-since>=400)) toggle=true;
        if(toggle || open) {latched=true;tapUntil=0;}
        if(!l.b1) {
            if(since && !latched) tapUntil=now+95;
            since=0;latched=false;
        }
        x=l.b1;
        use=now<tapUntil;
        const bool panel=open || toggle;
        if(panel!=wasPanel) blockClick=blockAccept=blockBack=blockMove=true;
        wasPanel=panel;
        blockClick=blockClick && r.trigger>.35f;
        blockAccept=blockAccept && r.b1;
        blockBack=blockBack && (r.b2 || l.menu || r.menu);
        blockMove=blockMove && l.sx*l.sx+l.sy*l.sy>.09f;
    }
};
} // namespace tracking
