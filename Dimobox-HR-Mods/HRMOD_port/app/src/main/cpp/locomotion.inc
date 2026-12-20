// See m_camera.nut. The axes of the local nodes are right, forward and up.
void Game::cacheCamera(const Archives& A){
    std::vector<uint8_t> bytes;
    std::vector<Skeleton> skeletons;
    for(auto& c:cameraTracks)c={};
    if(!A.read("data/camera/camera.hkt",bytes) ||
       !loadHkt(bytes,&skeletons,nullptr) || skeletons.empty())return;
    const auto& sk=skeletons.front();
    const char* names[]={"run","sprint","bottom_jump_up1","bottom_jump_front1",
                         "bottom_jump_landing1","idle_left","idle_right","shake_constant"};
    std::vector<Xform> sample;
    int loaded=0;
    for(int i=0;i<8;i++){
        const char* target=(i>=2 && i<=4)?"Camera_ManipulationNode":
                           (i==5 || i==6)?"Camera_OrbitNode":"Camera_Node";
        auto bone=std::find(sk.names.begin(),sk.names.end(),target)-sk.names.begin();
        if(size_t(bone)>=sk.ref.size())continue;
        std::vector<Clip> clips;
        if(!A.read(std::string("data/camera/animations/")+names[i]+".hkt",bytes) ||
           !loadHkt(bytes,nullptr,&clips) || clips.empty() || clips.front().frames<2)continue;
        auto& c=cameraTracks[i];c.seconds=clipLen(&clips[0]);
        if(!(c.seconds>0 && c.seconds<10)){c={};continue;}
        bool good=true;
        for(int f=0;f<CameraTrack::count;++f){
            clips[0].sample(c.seconds*f/(CameraTrack::count-1),false,sk,sample);
            const auto& x=sample[bone];
            for(int j=0;j<3;j++)
                c.keys[f][j]=2.f*std::asin(ViewMotion::clamp(x.q[j]*(x.q[3]<0?-1.f:1.f),-1.f,1.f));
            c.keys[f][3]=x.t[2]-sk.ref[bone].t[2];
            for(float v:c.keys[f])if(!std::isfinite(v) || std::abs(v)>.2f)good=false;
        }
        if(good)loaded++;else c={};
    }
    LOGI("sway camera: %d/8 original tracks",loaded);
}

void Game::updateCamera(ViewMotion& m,float dt){
    auto* c=cameraTracks;
    auto& bank=c[m.rollDegrees<0?5:6];
    if(bank.seconds>0)m.roll=bank.at(0,1)*std::abs(m.rollDegrees)*.5f;
    if(c[0].seconds>0 && c[1].seconds>0){
        const float u=m.phase/6.283185307f;
        auto gait=[&](int axis){
            float jog=c[0].at(u*c[0].seconds,axis), fast=c[1].at(u*c[1].seconds,axis);
            return (jog+(fast-jog)*m.sprintMix)*m.amp;
        };
        m.pitch+=gait(0)-.0019f*m.amp*std::sin(m.phase*2);
        m.roll+=gait(1);
        m.yawOffset=gait(2);
    }
    const auto& jump=c[m.jumpTime>=0?(m.jumpForward?3:2):4];
    float time=m.jumpTime>=0?m.jumpTime:m.landTime;
    bool use=time>=0 && time<jump.seconds;
    m.jumpHeight=ViewMotion::follow(m.jumpHeight,use?jump.at(time,3):0,36,dt);
    m.jumpPitch=ViewMotion::follow(m.jumpPitch,use?jump.at(time,0):0,36,dt);
    m.height+=m.jumpHeight;
    m.pitch+=m.jumpPitch;
    if(c[7].seconds>0){
        m.shakeTime=std::fmod(m.shakeTime,c[7].seconds);
        for(int j=0;j<3;j++)m.shakeAngles[j]=c[7].at(m.shakeTime,j);
    }
}

// Sample the installed player's movement clips once. Keep only offsets from
// their neutral poses so that switching clips cannot move the aiming origin.
void Game::cacheLocomotion(const Archives& A) {
    cacheCamera(A);
    if(boneHead<0 || boneHand<0)return;
    static const char* names[3][3]={
        {"kinetic/top_idle_stand_kinetic","kinetic/top_run_stand_kinetic","kinetic/top_sprint_stand_kinetic"},
        {"energetic/top_idle_stand_energetic","energetic/top_run_stand_energetic","energetic/top_sprint_stand_energetic"},
        {"sword/top_idle_stand_sword","sword/top_run_stand_0_sword","sword/top_sprint_stand_0_sword"}
    };
    for(int w=0;w<3;++w)for(int mode=0;mode<3;++mode){
        auto& curve=locomotion[w][mode];
        curve={};
        const Clip* clip=bodyModel.clip(A,names[w][mode]);
        if(!clip || clip->frames<2)continue;
        constexpr int N=MotionKeys::count;
        float average[9]{},first[12]{},peak[9]{};
        for(int i=0;i<N;++i){
            clip->sample(clipLen(clip)*i/N,true,bodyModel.sk,pose);
            skinPalette(bodyModel.sk,pose,world,pal);
            const float *h=world.data()+16*boneHead,*g=world.data()+16*boneHand;
            auto& key=curve.keys[i];
            for(int j=0;j<3;j++){
                key[j]=h[12+j];
                key[j+3]=g[12+j]-h[12+j];
            }
            if(!i)std::copy(g,g+12,first);
            // Antisymmetric part of R_hand(t) * transpose(R_hand(0)).
            for(int j=0;j<3;++j)for(int b=0;b<12;b+=4){
                int p=b+(j+1)%3,q=b+(j+2)%3;
                key[6+j]+=.5f*(first[p]*g[q]-first[q]*g[p]);
            }
            for(int j=0;j<9;++j)average[j]+=key[j]/N;
        }
        bool finite=true;
        for(auto& k:curve.keys)for(int j=0;j<9;++j){
            k[j]-=average[j];
            finite=finite && std::isfinite(k[j]);
            peak[j]=std::max(peak[j],std::abs(k[j]));
        }
        if(!finite){curve={};continue;}
        const float bounds[]={.016f,.009f,.023f,.027f,.021f,.022f,.038f,.050f,.042f};
        for(auto& k:curve.keys)for(int j=0;j<9;++j){
            float limit=bounds[j]*(mode?1.f:.19f);
            if(peak[j]>limit)k[j]*=limit/peak[j];
            if(peak[j]>.0001f)curve.valid=true;
        }
        LOGI("sway %s: %d frames head %.4f hand %.4f",names[w][mode],clip->frames,peak[2],peak[5]);
    }
}

void Game::updateSway(ViewMotion& m,float amount) {
    auto& clips=locomotion[katana?2:curGun];
    const float swing=std::sin(m.phase-.42f),stride=m.amp,run=m.sprintMix;
    const float walk[]={m.side,0,.019f*stride*(-std::cos(m.phase*2)-.16f*std::sin(m.phase*4)),
                        swing*.022f*stride,0,(1-swing*swing)*.013f*stride,0,-swing*.034f*stride,swing*.028f*stride};
    float key[9];
    for(int j=0;j<9;j++){
        float a=clips[1].valid ? clips[1].at(m.phase,j)*stride : walk[j];
        float b=clips[2].valid ? clips[2].at(m.phase,j)*stride : a;
        key[j]=(a+(b-a)*run)+clips[0].at(m.clock,j)*(1-stride);
    }
    // Keep stair compensation and the collision/landing spring independent of head animation.
    m.side+=.55f*(key[0]-walk[0]);
    m.height+=.55f*(key[2]-walk[2])-.32f*m.lift;
    m.pitch-=m.lift*.16f;
    // Sprint posture is independent of the head-bob slider, even with no sway.
    const float lower=run*run*(3.f-2.f*run);
    bob[0]=-.027f*lower+amount*(key[3]+.19f*m.lagX);
    bob[1]=amount*(key[4]-.012f*m.dashMix+.012f*run*stride);
    bob[2]=-.066f*lower+amount*(key[5]+m.drop*.25f-m.lift+.14f*m.lagY);
    gaitPitch=-.19f*lower+amount*(key[6]+m.lagY-.55f*m.lift+.3f*m.drop);
    gaitRoll=.12f*lower+amount*(key[7]+m.roll*.65f-.35f*m.lagX);
    gaitYaw=amount*(key[8]+m.roll*.45f+m.lagX);
}

void Game::swayAxes(float* right,float* forward,float* up) const {
    if(vr)return;
    auto rotate=[](float* a,float* b,float angle){
        float c=std::cos(angle),s=std::sin(angle);
        for(int j=0;j<3;j++){
            float tmp=c*a[j]+s*b[j];
            b[j]=c*b[j]-s*a[j];
            a[j]=tmp;
        }
    };
    rotate(forward,up,gaitPitch);
    rotate(forward,right,gaitYaw);
    rotate(right,up,gaitRoll);
}
