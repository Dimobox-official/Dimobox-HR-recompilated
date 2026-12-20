// Local player. Sample once per simulation tick and share the skin palette between eyes.
#pragma once
#include "anim.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace hr {

struct AvatarRig {
    const Clip *idle = nullptr, *run[8]{}, *sprint = nullptr, *jump = nullptr,
               *land = nullptr, *seat = nullptr;
    const Clip *torso[2][3]{}, *mount[3]{}, *unmount[3]{}, *turn[2]{}, *stop=nullptr;
    const Clip *jumpUp=nullptr,*jumpFar=nullptr,*landFast=nullptr,*dead=nullptr,*fall=nullptr;
    const Clip *swordMove[2]{},*useAction=nullptr;
    int equipped=-1,previous=-1;
    float swapTime=1,stopTime=1,turnTime=0,useTime=0;
    bool rightTurn=false,launched=false;
    int hips = -1, spine = -1, chest = -1, hand = -1, slot = -1;
    std::vector<uint8_t> upper;
    std::vector<Xform> pose, target, scratch;
    std::vector<float> world, palette;
    float model[16]{}, facing[2]{1,0};
    float gait = 0, clock = 0, air = 0, contact = 1, speed = 0, pitch = 0;
    bool bound = false;

    void reset() {
        pose.clear(); world.clear(); palette.clear();
        equipped=previous=-1;swapTime=stopTime=1;turnTime=useTime=0;useAction=nullptr;launched=false;
        contact = 1; air = clock = speed = pitch = gait = 0;
        facing[0] = 1; facing[1] = 0;
    }

    template<class Loader>
    void bind(const Skeleton& sk, Loader load) {
        bound = true;
        auto id = [&](const char* name) {
            auto it = std::find(sk.names.begin(), sk.names.end(), name);
            return it == sk.names.end() ? -1 : int(it - sk.names.begin());
        };
        hips = id("Hips"); spine = id("Spine"); chest = id("Spine1");
        hand = id("RightHand"); slot = id("RightHandSlot");
        if (spine < 0 || chest < 0 || hips < 0 || hand < 0 || slot < 0 ||
            sk.parents.size()!=sk.names.size() || sk.ref.size()!=sk.names.size()) return;
        // The Havok files contain all 73 tracks even in clips labelled top/bottom.
        // Select the subtree above Spine. Spine itself cancels the pelvis twist
        // in side steps and must keep the authored lower-body rotation.
        upper.assign(sk.names.size(), 0);
        for (int i=0; i<int(sk.names.size()); ++i) {
            const int parent = sk.parents[i];
            upper[i] = i == chest || (parent >= 0 && parent < i && upper[parent]);
        }
        idle = load("bottom_idle_stand");
        if (!idle || idle->frames < 2) { idle = nullptr; return; }
        for (int i=0; i<8; ++i) run[i] = load("bottom_run_stand_" + std::to_string(i*45));
        sprint = load("bottom_sprint_stand_0");
        jump = load("bottom_jump_front1");
        land = load("bottom_jump_landing1");
        seat = load("bottom_idle_crouch");
        jumpUp=load("bottom_jump_up1");jumpFar=load("bottom_jump_front2");
        landFast=load("bottom_jump_landing2");stop=load("bottom_run_stand_0_stop");
        turn[0]=load("bottom_legs_rotate_left");turn[1]=load("bottom_legs_rotate_right");
        dead=load("full_idle_stand_dead");fall=load("full_jump_fly");
        mount[0]=load("kinetic/top_kinectic_mount");unmount[0]=load("kinetic/top_kinectic_unmount");
        mount[1]=load("energetic/top_energetic_mount");unmount[1]=load("energetic/top_energetic_unmount");
        mount[2]=load("sword/top_idle_stand_sword_mount1");unmount[2]=load("sword/top_idle_stand_sword_unmount1");
        swordMove[0]=load("sword/top_run_stand_0_sword");swordMove[1]=load("sword/top_sprint_stand_0_sword");
        for (int g=0; g<2; ++g) {
            const std::string kind = g ? "energetic" : "kinetic";
            int i=0;
            for (auto action : {"idle","run","sprint"})
                torso[g][i++] = load(kind + "/top_" + action + "_stand_" + kind);
        }
    }

    static void mix(Xform& a, const Xform& b, float weight) {
        if (weight <= 0) return;
        if (weight >= 1) { a = b; return; }
        float dot = 0, norm = 0;
        for (int k=0; k<4; ++k) dot += a.q[k]*b.q[k];
        const float qWeight = dot < 0 ? -weight : weight;
        for (int k=0; k<4; ++k) {
            a.q[k] = (1-weight)*a.q[k] + qWeight*b.q[k];
            norm += a.q[k]*a.q[k];
        }
        const float inv = 1.f / std::sqrt(std::max(norm,1.e-12f));
        for (float& x : a.q) x *= inv;
        for (int k=0; k<3; ++k) {
            a.t[k] += (b.t[k]-a.t[k])*weight;
            a.s[k] += (b.s[k]-a.s[k])*weight;
        }
    }

    static void tilt(Xform& bone, float radians) {
        const float s = std::sin(.5f*radians), c = std::cos(.5f*radians);
        float* q = bone.q;
        const float x=q[0], y=q[1], z=q[2], w=q[3];
        q[0]=x*c+w*s; q[1]=y*c-z*s; q[2]=z*c+y*s; q[3]=w*c-x*s;
    }

    static float period(const Clip* c) {
        return c ? std::max(.01f, (c->frames-1)*c->frameDur) : 1.f;
    }

    void step(const Skeleton& sk, const float* feet, const float* vel,
              const float* look, bool grounded, float dt, int view, int item,
              const Clip* action, float at, bool repeat, float* grip,bool fullBody=false,bool preview=false) {
        if (!idle) return;
        dt = std::clamp(dt, 0.f, .1f);
        const bool seated = view == 3;
        const float l = std::hypot(look[0],look[1]);
        const float delta=std::atan2(facing[1]*look[0]-facing[0]*look[1],facing[0]*look[0]+facing[1]*look[1]);
        if(!pose.empty() && std::abs(delta)>dt*.75f && std::abs(delta)<1.2f){
            rightTurn=delta>0;turnTime=.18f;
        }else turnTime=std::max(0.f,turnTime-dt);
        if (l > .0001f) { facing[0]=look[0]/l; facing[1]=look[1]/l; }
        const float fx=facing[0], fy=facing[1];
        const float m[16] = {fy,-fx,0,0, fx,fy,0,0, 0,0,1,0, feet[0],feet[1],feet[2],1};
        std::memcpy(model, m, sizeof m);
        const float current = seated ? 0.f : std::hypot(vel[0],vel[1]);
        const float smooth = pose.empty() ? 1.f : 1.f-std::exp(-18.f*dt);
        stopTime=(speed>2.f && current<.25f && grounded && !seated)?0:stopTime+dt;
        speed += (current-speed)*smooth;
        const float aim = seated ? 0.f : std::clamp(std::atan2(look[2],l),-.95f,.95f);
        pitch += (aim-pitch)*smooth;
        const float forward = fx*vel[0] + fy*vel[1], right = fy*vel[0] - fx*vel[1];
        const float move = std::clamp((speed-.12f)/2.4f,0.f,1.f);
        const float fast = std::clamp((speed-9.15f)*.6f,0.f,1.f)
                         * std::clamp((forward/std::max(.01f,current)-.60f)*3.f,0.f,1.f);
        clock += dt;
        if (grounded || seated) {
            if (air > .08f) contact = 0;
            contact += dt;
            air = 0;
            gait += dt*std::min(speed,10.f)/(3.28f+.77f*fast);
            gait -= std::floor(gait);
        } else {
            if(air==0)launched=current>1.2f;
            air+=dt;
        }
        auto blendClip = [&](const Clip* c, float time, bool loop, float weight) {
            if (!c || weight <= 0) return;
            if (weight >= 1) { c->sample(time,loop,sk,target); return; }
            c->sample(time,loop,sk,scratch);
            for (size_t j=0; j<target.size(); ++j) mix(target[j],scratch[j],weight);
        };
        idle->sample(clock,true,sk,target);
        if (seated && seat) {
            seat->sample(clock,true,sk,target);
            target[hips].t[2] += .17f;
        } else if (air > .035f && jump) {
            // The first jump arc is followed by a loop of airborne strides.
            // Vertical displacement comes from physics, never from root motion.
            auto* start=(!launched && jumpUp)?jumpUp:jump;
            // The input has already launched the capsule. Skip the anticipation
            // frames during which the authored feet still push against the floor.
            start->sample(.16f+air,false,sk,target);
            if(launched && air>.45f)blendClip(jumpFar,air-.45f,true,std::min(1.f,(air-.45f)*8));
            if(air>1.f)blendClip(fall,air-1.f,true,std::min(1.f,(air-1.f)*6));
        } else {
            if (move > .001f && current > .10f) {
                float sector = std::atan2(right,forward) * (4.f/3.141592654f);
                if (sector < 0) sector += 8.f;
                const int idx = int(sector) & 7;
                const float f = sector - std::floor(sector);
                const Clip* a = run[idx];
                const Clip* b = run[(idx+1)&7];
                if (!a) a = run[0];
                // Mix neighbours by the same normalized step phase, then ease
                // out of standing. A second 50/50 blend would bias one foot.
                blendClip(a,gait*period(a),true,1.f);
                blendClip(b,gait*period(b),true,f);
                blendClip(sprint,gait*period(sprint),true,fast);
                if (move < 1.f) blendClip(idle,clock,true,1.f-move);
            }
            if(current<.25f && turnTime>0)blendClip(turn[rightTurn],clock,true,turnTime/.18f);
            if(stop && current<.25f && stopTime<period(stop))blendClip(stop,stopTime,false,std::min(1.f,(period(stop)-stopTime)*7));
            const Clip* touch=launched && landFast?landFast:land;
            if(touch && contact<period(touch))
                blendClip(touch,contact,false,std::min(1.f,(period(touch)-contact)*6.f));
        }
        const Clip* upperClip = action;
        if (!action) {
            const int g = item == 1;
            const int type = fast > .5f ? 2 : move > .5f ? 1 : 0;
            upperClip = torso[g][type] ? torso[g][type] : torso[g][0];
            at = type ? gait*period(upperClip) : clock;
            repeat = true;
        }
        item=std::clamp(item,0,2);
        if(equipped!=item){previous=equipped;equipped=item;swapTime=previous<0?1.f:0.f;}
        swapTime+=dt;
        if(!fullBody && !seated){
            if(item==2 && move>.5f && (!action || repeat) && swordMove[fast>.5f]){
                upperClip=swordMove[fast>.5f];at=gait*period(upperClip);repeat=true;
            }
            if(swapTime<.45f && previous>=0 && (!action || repeat)){
                bool out=swapTime<.20f;
                const Clip* change=out?unmount[previous]:mount[item];
                if(change){upperClip=change;at=(out?swapTime/.20f:(swapTime-.20f)/.25f)*period(change);repeat=false;}
            }
        }
        if(fullBody && action)action->sample(at,repeat,sk,target);
        else if (upperClip) {
            upperClip->sample(at,repeat,sk,scratch);
            for (size_t i=0; i<target.size(); ++i) if (upper[i]) target[i]=scratch[i];
        }
        if(!fullBody)tilt(target[chest],pitch*.70f);
        // Ignore extracted trajectory for all clips, including diagonals.
        target[0].t[0] = target[0].t[1] = target[0].t[2] = 0;
        if (pose.empty() || preview) pose=target;
        else {
            const float alpha = 1.f-std::exp(-32.f*dt);
            for (size_t i=0;i<pose.size();++i) mix(pose[i],target[i],alpha);
        }
        skinPalette(sk,pose,world,palette);
        std::memcpy(grip,&world[slot*16],16*sizeof(float));
        // HandSlot contains the rotation for the item and an asset-specific
        // displacement. Use the palm as the common origin for custom meshes.
        for(int k=0;k<3;++k) grip[12+k] = world[hand*16+12+k] + .04f*grip[4+k];
        float local[16]; std::memcpy(local,grip,sizeof local);
        mat4Mul(model,local,grip);
    }
};
} // namespace hr
