// Fixed definition numbers keep checkpoint references deterministic. Only load
// the extra skin when its first live actor appears on this map.
static const char* const extraModels[]={
    "data/dlc1_characters/lucio/lucio","data/dlc1_characters/lucio_laser/lucio_laser",
    "data/dlc1_characters/police_gunship/police_gunship","data/dlc1_characters/police_gunship/police_gunship",
    "data/dlc1_characters/zombie/zombie","data/dlc1_characters/zombie/zombie",
    "data/dlc1_characters/zombie/zombie","data/dlc1_characters/zombie/zombie",
    "data/characters/gorillas/dlc1_gorilla_armoured","data/dlc1_characters/levi/levi_body_carrier",
    "data/dlc1_characters/jet_robot/jet_robot","data/characters/boss/atlas/atlas",
    "data/characters/boss/building_robot/building_robot"
};
static constexpr int extraCount=int(sizeof(extraModels)/sizeof(extraModels[0]));
static bool isMajor(const EnemyDef& d){
    return !std::strcmp(d.name,"jet_robot") || !std::strcmp(d.name,"boss_atlas") ||
           !std::strcmp(d.name,"boss_building_robot");
}
const char* Game::bossStatus(bool english,float& hp,float& shield,int& phase) const {
    const char* label=nullptr;
    float nearest=1e12f;
    for(const auto& actor:enemies){
        if(actor.gone || actor.state==4 || actor.hp<=0 || !actor.state)continue;
        const auto& d=defs[actor.def];
        if(!isMajor(d))continue;
        const float dx=lastPl[0]-actor.body.pos[0],dy=lastPl[1]-actor.body.pos[1];
        const float distance=dx*dx+dy*dy;
        if(distance>=nearest)continue;
        nearest=distance;
        label=!std::strcmp(d.name,"jet_robot")?(english?"JET ROBOT":"РЕАКТИВНЫЙ РОБОТ"):
              !std::strcmp(d.name,"boss_atlas")?(english?"ATLAS":"АТЛАС"):(english?"TOWER ROBOT":"БАШЕННЫЙ РОБОТ");
        hp=std::clamp(actor.hp/d.hp,0.f,1.f);
        shield=actor.shieldTime>0?std::clamp(actor.guard/(d.speed==0?450.f:600.f),0.f,1.f):0.f;
        phase=hp<1.f/3?3:hp<2.f/3?2:1;
    }
    return label;
}
void Game::extendRoster(){
    baseRoster=defs.size();
    auto add=[&](EnemyDef d)->EnemyDef&{
        d.model=int(models.size());
        models.emplace_back(new SkinnedModel());
        defs.push_back(d);
        return defs.back();
    };
    for(int laser=0;laser<2;++laser){
        auto& d=add({laser?"lucio_laser":"lucio",0,laser?900.f:150.f,1.22f,3.8f,22,.53f,1.45f,3.4f,
            "idle_1","run","attack_melee",nullptr,nullptr,"automatic_hit_front",false});
        d.sfx=2;d.xp=laser?120:65;
        if(laser){d.fire="laser_fire";d.aim="laser_fire_start";d.burst=5;d.shotDmg=8;d.fireCd=3.5f;d.fireDist=58;}
    }
    for(int laser=0;laser<2;++laser){
        auto& d=add(defs[13]);
        d.name=laser?"police_gunship_laser":"police_gunship";d.hp=285;d.height=3.25f;d.radius=4.1f;
        d.run=d.idle="fly_idle_1";d.hit="hit_long1";d.death1="hit_long1";d.death2="hit_long2";
        if(laser){d.shot=5;d.burst=5;d.shotDmg=9;}
    }
    for(int type=0;type<4;type++){
        static const char* names[]={"dlc_zombie","zombie_fast","zombie_spitter","zombie_suicider"};
        auto& d=add({names[type],0,type==1?75.f:90.f,type==1?1.32f:.76f,2.f,13,.44f,.42f,1.9f,
            "idle",type==1?"run":"run_lame",type==3?"explode":"attack_right_hand_01",
            "hit_to_death","hit_to_death","hit_into_chest",type==3});
        d.sfx=3;
        if(type==2){d.shot=4;d.aim="idle";d.fire="attack_vomit";d.fireCd=3.8f;d.fireDist=20;d.shotDmg=12;}
    }
    auto& armor=add(defs[2]);armor.name="gorilla_armoured";armor.hp=600;
    auto& carrier=add(defs[13]);carrier.name="levi_carrier";carrier.idle=carrier.run="fly_idle_1";
    carrier.shot=4;carrier.burst=1;carrier.shotDmg=23;carrier.fireCd=4;
    auto& jet=add({"jet_robot",0,1200,.65f,6,27,.56f,3.7f,7.5f,"idle_1","walk","attack_stomp_l",
                    "death_freeze","death_freeze","attack_suck_loop_hit_damage",false});
    jet.shot=4;jet.fire="attack_bomb_launch";jet.sfx=2;jet.xp=500;jet.drops=0;
    auto& atlas=add({"boss_atlas",0,9000,.55f,6,24,.65f,3.8f,20,"idle","walk","kick","death_2","death1_start","hit1",false});
    atlas.sfx=2;atlas.shot=5;atlas.fire="fire_r_attack1";atlas.xp=500;atlas.drops=0;
    auto& tower=add({"boss_building_robot",0,12000,0,0,0,1,5,11,"climbing_01_still","climb_idle_01","taunt_01",
                     "last_death","last_death","taunt_01",false});
    tower.shot=5;tower.fire="fire_01_center";tower.fireCd=3.4f;tower.shotDmg=12;tower.sfx=2;tower.xp=500;tower.drops=0;
}

int Game::extraEnemy(const std::string& c) const {
    auto has=[&](const char* s){return c.find(s)!=std::string::npos;};
    if(!baseRoster || has("remains") || has("dead_") || has("scene_intro") || has("cutscene"))return -1;
    int n=-1;
    if(has("lucio"))n=has("laser")?1:0;
    else if(c.rfind("mid1_police_gunship",0)!=0 && (has("police_gunship")||has("dlc_police")))n=has("laser")?3:2;
    else if(has("zombie"))n=has("suicid")?7:has("spitter")?6:has("fast")?5:has("dlc")?4:-1;
    else if(has("gorilla_armour")||has("gorilla_armor"))n=8;
    else if(has("levi_carrier")||has("levi_worker"))n=9;
    else if(has("jet_robot_arena")||c=="jet_robot"||c.rfind("jet_robot|",0)==0)n=10;
    else if(c=="boss_atlas")n=11;
    else if(c=="boss_building_robot")n=12;
    return n<0?-1:int(baseRoster)+n;
}

bool Game::loadExtra(int id){
    int idx=id-int(baseRoster);
    if(idx<0 || idx>=extraCount || id>=int(defs.size()) || !arch)return false;
    const auto& d=defs[id];auto& m=*models[d.model];
    if(m.vao)return true;
    if(!m.load(*arch,extraModels[idx]) || !m.clip(*arch,d.idle)){
        LOGI("roster missing: %s (%s)",d.name,m.error.c_str());
        m.destroy();return false;
    }
    LOGI("roster ready: %s, bones=%zu",d.name,m.sk.names.size());
    return true;
}
