// Called inside Game::update. This skeleton climbs the tower in absolute
// map coordinates. Use the same animated pelvis for aim, culling and hits.
// Ground integration and steering would otherwise move the whole tower rig.
if(std::strcmp(df.name,"boss_building_robot")==0){
    SkinnedModel& model=*models[e.model];
    auto play=[&](const char* name,bool loop){
        if(!e.anim||std::strcmp(e.anim,name)!=0)setAnim(e,name,loop);
    };
    if(e.state==4){
        play("last_death",false);
    }else if(!frozen){
        const int phase=e.hp>df.hp*.66667f?0:e.hp>df.hp*.33333f?1:2;
        const char* rest[]={"climb_idle_01","climb_idle_02","climb_idle_03"};
        const char* shot[]={"fire_01_center","fire_02_center","fire_03_center"};
        const char* climb[]={"climbing_01","climbing_02","climbing_04"};
        if(e.spec!=phase){
            e.spec=phase;e.state=1;e.shotT=3.f;e.shieldTime=1.5f;e.guard=450;
            play(climb[phase],false);
        }
        e.shieldTime=std::max(0.f,e.shieldTime-dt);
        if(!e.anchoredTower)e.yaw=std::atan2(dy,dx);
        const bool moving=e.anim&&std::strcmp(e.anim,climb[phase])==0&&e.clip&&e.animT<e.clip->duration;
        if(!moving){
            if(e.state==5){
                if(!e.attackDone&&e.animT>.48f){
                    e.attackDone=true;
                    EnemyDef projectile=df;
                    if(e.attackStep%3==0){projectile.shot=4;projectile.shotDmg=21.f;}
                    enemyFire(e,projectile,eye,col);
                }
                if(!e.clip||e.animT>=e.clip->duration){e.state=1;e.shotT=df.fireCd;}
            }else if((e.shotT-=dt)<=0&&dist<110.f){
                e.state=5;e.attackDone=false;
                const char* drop[]={"drop_attack_01","drop_attack_02","drop_attack_03"};
                const char* side[]={"fire_01_left","fire_02_left","fire_03_left"};
                ++e.attackStep;
                play(e.attackStep%3==0?drop[phase]:e.attackStep%3==2?side[phase]:shot[phase],false);
            }else play(rest[phase],true);
        }
    }
    const int pelvis=model.bone("pelvis");
    if(e.anchoredTower&&e.clip&&pelvis>=0){
        e.clip->sample(e.animT,e.loop,model.sk,pose);
        skinPalette(model.sk,pose,world,pal);
        std::memcpy(e.body.pos,world.data()+size_t(pelvis)*16+12,12);
        e.body.pos[2]-=df.height*.5f;
    }
    continue;
}
