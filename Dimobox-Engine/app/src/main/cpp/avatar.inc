// Runtime glue between the sandbox camera, the shared skin renderer and the
// authored player animation set. No controller or visibility state is saved.
void Game::updateAvatar(const Archives& A, const Player& pl, const float* fwd, float dt) {
    if (!avatarView || !bodyOk) {
        if (!avatar.pose.empty()) avatar.reset();
        return;
    }
    if (!avatar.bound) {
        avatar.bind(bodyModel.sk, [&](const std::string& name) { return bodyModel.clip(A,name); });
        LOGI("avatar: bones=%zu idle=%d directions=%d jump=%d land=%d seat=%d",
            bodyModel.sk.names.size(),int(avatar.idle!=nullptr),
            int(std::count_if(std::begin(avatar.run),std::end(avatar.run),[](const Clip* c){return c!=nullptr;})),
            int(avatar.jump!=nullptr),int(avatar.land!=nullptr),int(avatar.seat!=nullptr));
    }
    bool loop = false;
    const Clip* action = nullptr;
    float t = 0;
    if (katana && kReady && !avatarExternalItem && avatarView != 3) {
        const KClip* k = kClipNow(loop);
        if (k) {
            action = k->c;
            t = loop ? (kState==0 ? kIdleT : kT) : std::min(kT*(kState==4 ? kCutRate : 1.f), k->len);
        }
    }
    if(!playerInteraction.empty()){
        avatar.useAction=bodyModel.clip(A,playerInteraction);
        avatar.useTime=0;
        playerInteraction.clear();
    }
    bool full=false;
    const bool preview=playerAnimations.active() && avatarView==2;
    if(avatar.useAction){
        avatar.useTime+=dt;
        if(avatar.useTime>=hr::AvatarRig::period(avatar.useAction))avatar.useAction=nullptr;
        else if(avatarView!=3){action=avatar.useAction;t=avatar.useTime;full=true;loop=false;}
    }
    if(landT>=0 && landClip){action=landClip;t=landT;loop=false;full=true;}
    if(health<=0 && avatar.dead){action=avatar.dead;t=0;loop=false;full=true;}
    if(preview){
        action=&playerAnimations.current;
        playerAnimations.time=std::fmod(playerAnimations.time+dt,hr::AvatarRig::period(action));
        t=playerAnimations.time;full=loop=true;
    }
    avatar.step(bodyModel.sk,pl.pos,pl.vel,fwd,pl.onGround,dt,avatarView,katana?2:curGun,
                action,t,loop,avatarHand,full,preview);
}

void Game::drawAvatar(const float* cam) {
    if (!bodyOk || avatarView == 0 || avatar.palette.empty()) return;
    const float dx=cam[0]-avatar.model[12], dy=cam[1]-avatar.model[13];
    const float dz=cam[2]-(avatar.model[14]+1.f);
    const bool legs = avatarView==1 || (dx*dx+dy*dy<.11f && fabsf(dz)<1.15f);
    // The existing first-person sword clips already draw the whole suit.
    if (legs && katana && !vr && !avatarExternalItem && avatarView==1) return;
    const float ambient = rend.ambBoost;
    rend.ambBoost = .13f;
    rend.draw(bodyModel, avatar.model, avatar.palette, 0, false, 0, 0,
              legs ? SkinnedModel::Legs : SkinnedModel::FullAvatar);
    rend.ambBoost = ambient;
    if (legs || avatarView==3 || avatarExternalItem) return;
    if(playerAnimations.active()){
        const auto group=hr::PlayerLibrary::group(playerAnimations.current.name);
        if(group!="sword" && group!="kinetic" && group!="energetic")return;
        if(group=="sword" && swordOk && boneHand>=0){
            float item[16];mat4Mul(avatar.model,&avatar.world[16*boneHand],item);
            skinPalette(sword.sk,sword.sk.ref,world,pal);
            rend.draw(sword,item,pal);
        }else if(group!="sword" && gunsOk[group=="energetic"]){
            const int g=group=="energetic";
            auto& gun=guns[g];float item[16];std::memcpy(item,avatarHand,sizeof item);
            for(int j=0;j<3;j++)item[12+j]-=(g?.16f:.13f)*item[4+j]+(g?.10f:.11f)*item[8+j];
            skinPalette(gun.sk,gun.sk.ref,world,pal);
            rend.draw(gun,item,pal);
        }
        return;
    }
    if (katana && swordOk && boneHand>=0) {
        float item[16]; mat4Mul(avatar.model, &avatar.world[16*boneHand], item);
        skinPalette(sword.sk, sword.sk.ref, world, pal);
        rend.draw(sword, item, pal);
    } else if (gunsOk[curGun]) {
        SkinnedModel& gun = guns[curGun];
        float item[16]; std::memcpy(item,avatarHand,sizeof item);
        // Same grip coordinates as the VR hand in vrplay.inc. Keep the
        // animated wrist transform instead of anchoring a mesh to the camera.
        const float y = (curGun==0 ? .13f : .16f) + .035f*recoil;
        const float z = curGun==0 ? .11f : .10f;
        for (int k=0;k<3;++k) item[12+k] -= y*item[4+k] + z*item[8+k];
        if (gunCur) gunCur->sample(gunCt,gunLoop,gun.sk,pose);
        else pose = gun.sk.ref;
        gunLast = pose;
        skinPalette(gun.sk,pose,world,pal);
        rend.emScale = curGun==0 ? heat*heat : 1.f;
        rend.draw(gun,item,pal);
        rend.emScale = 1.f;
    }
}
