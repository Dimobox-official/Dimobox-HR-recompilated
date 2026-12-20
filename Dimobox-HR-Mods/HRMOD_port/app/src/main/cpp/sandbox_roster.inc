static constexpr int sbRoster=sbTabCount-2;
struct CombatEntry {const char* id;const char* title;};
static constexpr CombatEntry combatEntries[]={
    {"boss_atlas","Атлас"},{"boss_building_robot","Башенный робот"},{"jet_robot","Реактивный робот"},
    {"lucio","Люцио"},{"lucio_laser","Люцио с лазером"},{"gorilla_armoured","Горилла в броне"},
    {"bird_saw","Пила"},{"bird_bomb","Подрывник"},{"bird_stacker","Погрузчик"},
    {"gorilla","Горилла"},{"gorilla_ranged","Стрелок"},{"gorilla_grenadier","Гренадёр"},
    {"gorilla_slim","Лёгкая горилла"},{"cyborg_light","Лёгкий киборг"},{"cyborg_shotgun","Киборг с дробовиком"},
    {"cyborg_heavy","Тяжёлый киборг"},{"cyborg_melee","Рукопашный киборг"},{"trooper","Солдат"},
    {"levi_gunner","Леви со спаркой"},{"levi_fighter","Леви с ракетами"},{"levi_carrier","Леви-носитель"},
    {"police_gunship","Вертолёт"},{"police_gunship_laser","Вертолёт с лазером"},{"concrete_mixer","Бетономешалка"},
    {"zombie","Зомби"},{"dlc_zombie","Зомби из DLC"},{"zombie_fast","Бегун"},
    {"zombie_spitter","Плевальщик"},{"zombie_suicider","Подрывник-зомби"},{"atlas_drone|bird_saw","Дрон Атласа"},
    {"dlc1_bird_heli","Роторная пила"},{"bird_saw_jet_2","Лёгкая пила"},{"bird_saw_jet_3","Медленная пила"},
    {"bird_bomb_jet","Реактивная бомба"},{"lucio_jet","Люцио из ворот"},{"lucio_laser_jet","Лазер из ворот"}
};
static constexpr int combatPages=int(sizeof(combatEntries)/sizeof(combatEntries[0]))/6;
static_assert(sizeof(combatEntries)/sizeof(combatEntries[0])==combatPages*6);
bool Sandbox::spawnCombat(App& a,int index){
    if(index<0 || index>=combatPages*6 || !a.level)return false;
    auto& g=a.game;
    if(g.enemies.size()>=96){message(a,"Сначала убери роботов");return false;}
    SpawnInfo s{};s.chain=combatEntries[index].id;
    const int extra=g.extraEnemy(s.chain);
    const auto* d=extra>=0?&g.defs[extra]:nullptr;
    const bool boss=index<3;
    const float radius=d?d->radius:.9f;
    const bool fly=d?d->fly:(index==18 || index==19);
    float yaw=a.yaw,pitch=a.pitch;
    bool ok=false;
    for(float side:{0.f,.38f,-.38f,.76f,-.76f}){
        a.yaw=yaw+side;
        if(boss || fly)a.pitch=0;
        if(!point(a,s.pos,boss?23.f:fly?14.f:8.f,radius))continue;
        if(fly)s.pos[2]+=3.8f;
        float n[3],top[]={s.pos[0],s.pos[1],s.pos[2]+(d?d->height:2.f)*.72f};
        if(d && a.level->col.pushSphere(top,radius,n))continue;
        bool clear=true;
        for(const auto& actor:g.enemies)if(actor.hp>0 && !actor.gone &&
            std::hypot(actor.body.pos[0]-s.pos[0],actor.body.pos[1]-s.pos[1])<radius+g.defs[actor.def].radius+.4f)
            clear=false;
        if(!clear)continue;
        s.yaw=a.yaw+3.14159265f;
        ok=g.addEnemy(s,s.pos,-1,true);
        if(ok && !g.defs[g.enemies.back().def].neutral)++g.total;
        break;
    }
    a.yaw=yaw;a.pitch=pitch;
    message(a,ok?combatEntries[index].title:"Нужна свободная площадка и файлы модели");
    return ok;
}

#ifdef HR_PC
void Sandbox::testCombat(App& a){
    auto& g=a.game;
    if(!g.enemies.empty())return;
    int total=g.total,kills=g.kills,loaded=0;
    for(int i=0;i<combatPages*6;i++){
        SpawnInfo def{};def.chain=combatEntries[i].id;
        float pos[]={a.player.pos[0],a.player.pos[1]+24,a.player.pos[2]};
        if(!g.addEnemy(def,pos,-1,true))continue;
        auto& e=g.enemies.back();
        const auto& d=g.defs[e.def];
        bool valid=e.clip && (i<30 ? (i==29 || e.def==g.extraEnemy(def.chain) || def.chain==d.name)
              : (int(e.variant)==(i==31?Enemy::SawLight:i==32?Enemy::SawSlow:i-29)
                  && (i<34?e.def==(i==33?1:0):e.def==g.extraEnemy(def.chain))));
        if(e.variant==Enemy::Rotor){
            bool blade=false;
            if(g.rotorSkin)for(const auto& part:g.rotorSkin->subs)
                if(part.visible && part.name.find("smiglo")!=std::string::npos)blade=true;
            valid=valid && blade;
        }
        if(valid)loaded++;else LOGI("combat mismatched: %s vs %s",def.chain.c_str(),d.name);
        g.enemies.clear();
    }
    g.total=total;g.kills=kills;
    LOGI("combat catalogue: %d/%d",loaded,combatPages*6);
}
#endif
