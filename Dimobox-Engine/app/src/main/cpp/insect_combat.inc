        // Enter only after the level plan, death, EMP and notarget handlers.
        // Special numbers 1..7 belong to the common melee controller.
        if(e.variant==Enemy::JetBomb && e.state==1 && (e.stepT-=dt)<=0){
            float trail[]={e.body.pos[0]-.35f*cosf(e.yaw),e.body.pos[1]-.35f*sinf(e.yaw),e.body.pos[2]+.85f};
            emitFire(trail,.15f);
            e.stepT=.07f;
        }
        const bool rotor=e.variant==Enemy::Rotor;
        const bool laserBug=e.def==int(baseRoster)+1;
        const bool sawBug=e.def==int(baseRoster);
        if(rotor || sawBug || laserBug){
            enum { WindUp=8, Rush, Recover, Target, Burn, Entrance };
            auto resume=[&](){
                e.state=1;e.spec=0;e.st=0;e.rmZ=0;e.specCd=laserBug?df.fireCd:2.6f;
                setAnim(e,df.run,true);
            };
            auto face=[&](float speed){
                e.yaw+=std::clamp(angDiff(want,e.yaw),-speed*dt,speed*dt);
            };
            if(e.state==1 && e.sees && e.specCd<=0 && std::abs(dz)<4.f){
                if(laserBug && hd>df.range && hd<df.fireDist){
                    if(startSpecial(e,Target,"laser_fire_start",0,false))e.nextShot=0;
                }else if(!laserBug && hd>df.range+.6f && hd<(rotor?17.f:23.f)){
                    startSpecial(e,WindUp,rotor?"charge_fly_start":"charge_start",0,false);
                }
            }
            if(e.state==6 && e.spec>=WindUp && e.spec<=Entrance){
                if(e.spec==WindUp){
                    face(5);
                    e.body.update(col,dt,zero,false,false);
                    if(e.st>=std::clamp(clipLen(e.clip),.23f,.65f)){
                        if(!e.sees || !startSpecial(e,Rush,rotor?"charge_fly_cycle":"charge_run",0,false))resume();
                        else {
                            e.loop=true;
                            if(rotor){e.body.vel[2]=4.6f;e.body.onGround=false;}
                            at(voice(df.sfx,1),e.body.pos,.8f);
                        }
                    }
                }else if(e.spec==Rush){
                    const float x=cosf(e.yaw),y=sinf(e.yaw),speed=rotor?18.f:15.f;
                    const float vel[]={x*speed/9,y*speed/9};
                    const float oldX=e.body.pos[0],oldY=e.body.pos[1],mul=e.body.speedMul;
                    e.body.speedMul=1;
                    e.body.update(col,dt,vel,false,false);
                    e.body.speedMul=mul;
                    bool wall=e.st>.14f && std::hypot(oldX-e.body.pos[0],oldY-e.body.pos[1])<3.f*dt;
                    bool hit=hd<df.radius+1.f && std::abs(dz)<1.9f;
                    if(hit){
                        float from[]={oldX,oldY,e.body.pos[2]+1.f},dir[]={dx,dy,eye[2]-from[2]},t;
                        float l=std::max(.001f,std::hypot(hd,dir[2]));
                        for(auto& q:dir)q/=l;
                        if(!col.raycast(from,dir,l,t)){
                            hurtPlayer(rotor?30.f:40.f,e.body.pos);
                            pl.vel[0]+=x*(rotor?5:10);pl.vel[1]+=y*(rotor?5:10);
                        }else wall=true;
                    }
                    if(hit || wall || e.st>1.55f || dx*x+dy*y<-.7f){
                        const char* stop=rotor?(wall?"charge_fly_rebound":"charge_fly_landing"):"charge_stop";
                        if(!startSpecial(e,Recover,stop,0,false))resume();
                    }
                }else if(e.spec==Target || e.spec==Burn){
                    const bool active=e.spec==Burn;
                    face(active?.52f:4.f);
                    e.body.update(col,dt,zero,false,false);
                    // Track a point below eye level. Test both the map and player
                    // against this frame's finite beam, including during strafes.
                    Tracer ray{};
                    ray.laser=active?2:1;
                    ray.life=ray.maxLife=.055f;
                    memcpy(ray.a,e.body.pos,12);
                    ray.a[2]+=df.height*.68f;
                    float z=(pl.pos[2]+1.f-ray.a[2])/std::max(1.f,hd);
                    float norm=1.f/sqrtf(1+z*z);
                    float dir[]={cosf(e.yaw)*norm,sinf(e.yaw)*norm,z*norm};
                    float t;
                    float len=col.raycast(ray.a,dir,df.fireDist,t)?t:df.fireDist;
                    float along=(dx*dir[0]+dy*dir[1])/(norm*norm);
                    const bool onTarget=along>0 && along<len &&
                        std::hypot(dx-along*dir[0],dy-along*dir[1])<Player::radius+.1f &&
                        std::abs(ray.a[2]+along*dir[2]-pl.pos[2]-1.f)<.88f;
                    if(onTarget)len=along;
                    for(int j=0;j<3;j++)ray.b[j]=ray.a[j]+dir[j]*len;
                    tracers.push_back(ray);
                    if(!active && e.st>=.7f){
                        if(!e.sees || !startSpecial(e,Burn,"laser_fire",0,false))resume();
                        else {e.loop=true;e.nextShot=0;}
                    }else if(active){
                        e.nextShot-=dt;
                        if(e.nextShot<=0){
                            e.nextShot+=.2f;
                            if(onTarget)hurtPlayer(df.shotDmg,e.body.pos);
                        }
                        if(e.st>=1.f && !startSpecial(e,Recover,"laser_fire_stop",0,false))resume();
                    }
                }else{
                    e.body.update(col,dt,zero,false,false);
                    if(e.st>=clipLen(e.clip)){
                        const bool entrance=e.spec==Entrance;
                        resume();
                        if(entrance)e.specCd=0;
                    }
                }
                continue;
            }
        }
