// Inside the enemy update loop. Telegraph attacks with the original clips.
// Never append actors during the range-for: drones enter on the next tick.
if(isMajor(df)){
    if(e.state==4 || frozen || dt<=0)continue;
    const bool jet=!std::strcmp(df.name,"jet_robot");
    const int phase=e.hp<df.hp/3?2:e.hp<df.hp*2/3?1:0;
    e.shieldTime=std::max(0.f,e.shieldTime-dt);
    auto animate=[&](const char* clip,bool loop=false){
        if(!loop || e.anim!=clip)setAnim(e,clip,loop);
    };
    auto face=[&](float speed){
        float delta=angDiff(std::atan2(dy,dx),e.yaw);
        e.yaw+=std::clamp(delta,-speed*dt,speed*dt);
    };
    if(e.combatPhase!=phase){
        e.combatPhase=phase;e.attackStep=0;e.state=1;e.shotT=1.5f;e.burstLeft=0;
        if(phase){
            if(!jet){e.shieldTime=2.2f;e.guard=600;animate(phase==1?"destroy_gun_l":"destroy_gun_r");}
            else animate("attack_suck_loop_hit_damage");
        }else animate(jet?"jet_fly_post":"atlas_to_idle");
        LOGI("boss phase: %s %d",df.name,phase+1);
    }
    if(e.state==0)e.state=1;
    if(e.state==1){
        face(jet?1.8f:1.15f);
        if(e.shotT>0){
            e.shotT-=dt;
            const bool moving=hd>(jet?16.f:21.f) && e.shieldTime<=0 && (e.loop||!e.clip||e.animT>=clipLen(e.clip));
            const float stride[]={moving?std::cos(e.yaw):0.f,moving?std::sin(e.yaw):0.f};
            e.body.update(col,dt,stride,false,false);
            if(!e.clip||e.loop||e.animT>=clipLen(e.clip))animate(moving?df.run:df.idle,true);
            continue;
        }
        e.state=5;e.attackDone=false;e.st=0;e.burstLeft=0;
        int step=e.attackStep++%5;
        if(hd<df.range+1.f && step%2==0){
            e.spec=1;animate(jet?(step==0?"attack_stomp_l":"attack_stomp_r"):"kick");
        }else if(jet){
            if(step==1||step==4){e.spec=2;animate("attack_suck_start");}
            else {e.spec=3;animate("attack_bomb_launch");e.burstLeft=2+phase;}
        }else if(step==1){
            e.spec=4;animate("roar");pendingDrones=2;
            for(int j=0;j<3;j++)droneOrigin[j]=e.body.pos[j];
        }else if(step==3){
            e.spec=5;e.guard=600;e.shieldTime=2.4f;animate("shield_start");
        }else{
            e.spec=step==2?6:phase==2?7:8;
            animate(e.spec==6?"rockets":e.spec==7?"levitation_fire":phase==0?"fire_l":"fire_r_attack1");
            e.burstLeft=e.spec==6?3:4+phase;
        }
        e.nextShot=.42f;
    }
    if(e.state!=5)continue;
    const float len=e.clip?clipLen(e.clip):1.f;
    if(e.spec==1 || e.spec==4){
        if(!e.attackDone && e.animT>=len*.48f){
            e.attackDone=true;
            float radius=e.spec==4?15.f:df.range+1.6f;
            if(dist<radius){
                if(pl.onGround)hurtPlayer(e.spec==4?10.f:df.damage,e.body.pos);
                shake=std::max(shake,1.f-dist/radius);
                if(hd>.1f){pl.vel[0]+=dx*4/hd;pl.vel[1]+=dy*4/hd;}
            }
        }
    }else if(e.spec==2){
        face(.75f);
        if(e.st>.65f && e.st<2.75f){
            animate("attack_suck_loop",true);
            if(hd>.1f && hd<26 && (dx*std::cos(e.yaw)+dy*std::sin(e.yaw))>.78f*hd){
                float origin[]={e.body.pos[0],e.body.pos[1],e.body.pos[2]+3.5f};
                float ray[]={eye[0]-origin[0],eye[1]-origin[1],eye[2]-origin[2]},hit=0;
                float range=std::sqrt(ray[0]*ray[0]+ray[1]*ray[1]+ray[2]*ray[2]);
                for(float& v:ray)v/=range;
                if(!col.raycast(origin,ray,range,hit)){
                    pl.vel[0]-=dx*dt*22/hd;pl.vel[1]-=dy*dt*22/hd;
                    if(hd<6 && !e.attackDone){hurtPlayer(23,e.body.pos);e.attackDone=true;}
                }
            }
        }else if(e.st>=2.75f && e.loop)animate("attack_suck_stop");
    }else if(e.spec==5){
        if(e.shieldTime>0 && e.guard>0 && e.st>.55f)animate("shield_idle",true);
        if((e.shieldTime<=0 || e.guard<=0) && e.loop)animate("shield_stop");
    }else if(e.burstLeft>0){
        face(.85f);
        if(e.st>=e.nextShot){
            EnemyDef projectile=df;
            projectile.shot=jet?4:e.spec==6?3:5;
            projectile.shotDmg=jet?16.f:e.spec==6?18.f:10.f;
            enemyFire(e,projectile,eye,col);
            e.nextShot+=jet?.36f:.17f;--e.burstLeft;
        }
    }
    const float duration=e.spec==2?3.35f:e.spec==5?2.95f:std::clamp(len,.9f,3.8f);
    if(e.st>=duration && !e.burstLeft){
        e.state=1;e.shotT=1.65f-.32f*phase;e.st=0;
        animate(df.idle,true);
    }
    continue;
}
