// Only called from the desktop smoke process, whose saves live in its test directory.
static void battleTest(App& a){
    auto& w=a.world;
    auto& g=a.game;
    g.god=true;
    if(jetSpawn>=0){
        const bool closed=!w.ents[jetExit].active;
        w.fire(w.named("trigger_ba_phase_1"),"OnEnter");
        w.update(.1f,a.player.pos,a.cam);
        checkJet(a);
        int waves[2]{};
        for(int pass=0;pass<2;++pass){
            for(auto& actor:g.enemies){
                if(actor.spawnEnt<0 || actor.state==4 || w.ents[actor.spawnEnt].name.rfind("pass2_",0)!=0)continue;
                waves[pass]++;actor.state=4;actor.gone=true;
                w.childDied(actor.spawnEnt);
            }
            checkJet(a);
        }
        bool alive=w.ents[jetSpawn].spawnAlive==1;
        for(size_t i=0;i<g.enemies.size();i++)if(g.enemies[i].spawnEnt==jetSpawn){
            g.damageEnemy(*a.level,int(i),100000.f,nullptr,true);
            break;
        }
        for(auto& ev:g.worldEv)if(ev.first==jetSpawn && ev.second=="\x01")w.childDied(jetSpawn);
        g.worldEv.clear();checkJet(a);
        LOGI("battle jet: closed=%d wave1=%d wave2=%d boss=%d exit=%d",closed,waves[0],waves[1],alive,w.ents[jetExit].active);
        return;
    }
    if(!a.sb.active)return;
    const float forward[]={std::cos(a.yaw),std::sin(a.yaw),0};
    {
        const float xp=g.xp;
        g.xp=1400;
        bool ok=!g.install(6);
        for(int i=1;i<15;i++)ok=ok && g.install(i) && !g.install(i);
        ok=ok && g.xp==0 && g.maxHealth()>=125 && g.ep1Max==250 && g.maxArmor()>=100;
        HudState radar;
        Enemy enemy;enemy.hp=10;enemy.body.pos[0]=10;g.enemies.push_back(enemy);
        Game::Pickup orb{};orb.active=true;orb.info.xp=5;orb.info.m[13]=10;g.pickups.push_back(orb);
        float origin[]={0,0,0};
        g.fillRadar(radar,origin,0);
        ok=ok && radar.radarCount==2 && !radar.radar[0].xp && radar.radar[0].front>0 && radar.radar[1].xp && radar.radar[1].right<0;
        g.enemies.clear();g.pickups.pop_back();
        hr::ProgressStore saves; saves.base="./";
        hr::Progress user;user.suit=g.suit;
        ok=ok && saves.save(user) && saves.open(".") && saves.last.suit==32767;
        g.restoreSuit(1);g.xp=xp;g.armor=0;g.health=g.maxHealth();g.ep1=g.ep2=200;
        LOGI("suit test: installed=14 radar=%d ok=%d",radar.radarCount,ok);
    }
    const auto playerStart=a.player;
    const float hp0=g.health,armor0=g.armor;
    for(int id : {30,3,4,34,35}){
        g.enemies.clear();g.eshots.clear();g.tracers.clear();
        a.player=playerStart;
        g.god=false;g.health=100;g.armor=0;
        if(!a.sb.spawnCombat(a,id)){LOGI("insect spawn failed: %d",id);continue;}
        bool aimed=false,fired=false,rush=false,melee=false,door=false,plasma=false;
        for(int frame=0;frame<750;frame++){
            g.update(a.A,*a.level,a.player,a.cam,forward,false,.03333f);
            if(g.enemies.empty())break;
            const auto& actor=g.enemies.front();
            rush|=actor.state==6 && actor.spec==9;
            door|=actor.state==6 && actor.spec==13;
            melee|=actor.state==2;
            plasma|=!g.eshots.empty();
            for(auto& ray:g.tracers){
                aimed|=ray.laser==1;
                fired|=ray.laser==2;
            }
            if(g.health<100)break;
        }
        const bool ok=g.health<100 && !plasma && (id<34||door) &&
            (id==4 || id==35 ? aimed&&fired : id==30?rush:rush||melee);
        LOGI("insect test: id=%d door=%d rush=%d saw=%d aim=%d beam=%d plasma=%d damage=%.1f ok=%d",
            id,door,rush,melee,aimed,fired,plasma,100-g.health,ok);
    }
    a.player=playerStart;g.health=hp0;g.armor=armor0;g.god=true;
    for(int id=0;id<3;id++){
        g.enemies.clear();g.eshots.clear();g.pendingDrones=0;
        if(!a.sb.spawnCombat(a,id)){LOGI("battle spawn failed: %d",id);continue;}
        int phases=0,shots=0,peak=0;
        for(int frame=0;frame<540;frame++){
            if(frame==180 || frame==360){
                auto& actor=g.enemies.front();
                actor.hp=g.defs[actor.def].hp*(frame==180?.61f:.28f);
            }
            g.update(a.A,*a.level,a.player,a.cam,forward,false,.05f);
            auto& actor=g.enemies.front();
            int phase=id==1?actor.spec:actor.combatPhase;
            if(phase>=0 && phase<3)phases|=1<<phase;
            shots+=int(g.eshots.size());g.eshots.clear();
            peak=std::max(peak,int(g.enemies.size()));
        }
        g.damageEnemy(*a.level,0,100000.f,nullptr,true);
        LOGI("battle sandbox: id=%d phases=%d shots=%d peak=%d killed=%d",id,phases,shots,peak,g.enemies.front().state==4);
    }
}
