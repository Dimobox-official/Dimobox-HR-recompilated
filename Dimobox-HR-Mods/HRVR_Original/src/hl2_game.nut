// Additional weapons, local to the VR/mod-loader session. The equipped Redux
// instance remains in its slot. Only EP1 and EP2 belong to the saved inventory.
// The first seven profiles use the port's avatar_inventory.h timing and damage.
// Index order follows the thirteen models in pc_arch_hl2view.bin.
xr.hl2Profiles <- [null,
    {cap=18, wait=0.17, delay=1.43333, damage=5.0},  // pistol
    {cap=6,  wait=0.70, delay=3.66667, damage=40.0}, // .357
    {cap=45, wait=0.078,delay=1.50,    damage=4.0},  // SMG1
    {cap=30, wait=0.10, delay=1.56667, damage=8.0},  // AR2
    {cap=6,  wait=0.75, delay=0.55,    damage=8.0},  // shotgun, per shell
    {cap=1,  wait=0.65, delay=1.83333, damage=100.0},// crossbow
    {cap=1,  wait=0.75, delay=1.66667, damage=100.0},// RPG
    {cap=1,  wait=0.45, delay=0.95,    damage=90.0}, // grenade
    {cap=0,  wait=0.40, delay=0.0,     damage=10.0}, // crowbar
    {cap=0,  wait=0.38, delay=0.0,     damage=0.0},  // gravity gun
    {cap=0,  wait=0.85, delay=0.0,     damage=0.0},  // bugbait
    {cap=0,  wait=0.46, delay=0.0,     damage=15.0}, // stunstick
    {cap=1,  wait=0.43, delay=0.84,    damage=90.0}  // SLAM
];
// Local IW5 cache slots are disjoint from external script IDs (14..19).
xr.iwProfiles <- [
    {baseId=3,cap=30,wait=0.077,delay=2.33,damage=7.0},
    {baseId=3,cap=30,wait=0.095,delay=3.53,damage=9.0},
    {baseId=3,cap=30,wait=0.084,delay=2.47,damage=8.0},
    {baseId=3,cap=30,wait=0.082,delay=3.23,damage=7.0},
    {baseId=3,cap=30,wait=0.092,delay=2.33,damage=8.0},
    {baseId=3,cap=30,wait=0.08,delay=3.37,damage=8.0},
    {baseId=3,cap=20,wait=0.18,delay=3.50,damage=17.0},
    {baseId=3,cap=30,wait=0.083,delay=3.30,damage=8.0},
    {baseId=3,cap=30,wait=0.09,delay=2.67,damage=9.0},
    {baseId=3,cap=30,wait=0.075,delay=3.00,damage=6.0},
    {baseId=3,cap=32,wait=0.08,delay=3.03,damage=7.0},
    {baseId=3,cap=50,wait=0.067,delay=3.63,damage=6.0},
    {baseId=3,cap=36,wait=0.066,delay=3.97,damage=6.0},
    {baseId=1,cap=8,wait=0.24,delay=2.07,damage=26.0},
    {baseId=1,cap=12,wait=0.16,delay=1.92,damage=12.0},
    {baseId=1,cap=12,wait=0.13,delay=2.07,damage=11.0},
    {baseId=1,cap=20,wait=0.07,delay=2.93,damage=6.0},
    {baseId=1,cap=32,wait=0.071,delay=3.33,damage=6.0},
    {baseId=3,cap=8,wait=0.2,delay=3.58,damage=15.0},
    {baseId=3,cap=10,wait=0.34,delay=3.80,damage=38.0},
    {baseId=3,cap=5,wait=0.77,delay=4.07,damage=75.0},
    {baseId=3,cap=20,wait=0.3,delay=2.97,damage=24.0},
    {baseId=3,cap=5,wait=0.6,delay=4.47,damage=62.0},
    {baseId=3,cap=100,wait=0.084,delay=4.53,damage=7.0},
    {baseId=3,cap=1,wait=0.75,delay=2.6,damage=45.0}
];
xr.profileFor <- function(key) {
    if(key>=32 && key<32+iwProfiles.len())return iwProfiles[key-32];
    return key>=0 && key<hl2Profiles.len()?hl2Profiles[key]:null;
};
xr.hl2 <- {
    index=0, reserve=0, reload=-1, reloadCount=0, emptyCount=0, warned=false,
    owner=-1, phases=[], manual=false, token=0, magazines=[], next=[], mines=[], body=null, previous=null, until=0.0,
    armed=false, buttons=0, flag=0x04000000, blocked=false
};

// Keep the first fourteen indices fixed. A local sqrun add-on can append
// at most six profiles using one of the seven existing firearm models.
// The native reader receives display data only, never executable code.
xr.hl2WriteCatalog <- function(profiles)
{
    if (profiles.len()<=14) return true;
    local text="";
    for (local i=14;i<profiles.len();i++) {
        local p=profiles[i];
        text+=p.baseId.tostring()+" "+p.vk+" "+p.cap+" "+p.tag+" "+p.title+"\n";
    }
    try {
        local file=::QFileWriter("dimobox_weapons.txt");
        if (!file || file.IsInvalid()) return false;
        return file.Save(text)!=false;
    } catch (e) {return false;}
};

xr.hl2Numeric <- function(v,lo,hi)
{
    return (typeof v=="integer" || typeof v=="float") && v>=lo && v<=hi;
};

// Return the new wire ID, or zero on a malformed or duplicate definition.
// Clone only the supported fields so editing the caller's table later cannot
// desynchronize the capacity and key shown by the native chooser.
xr.addWeapon <- function(baseId,vk,tag,title,options=null)
{
    local id=hl2Profiles.len();
    if (id>=20 || typeof baseId!="integer" || baseId<1 || baseId>7 ||
        typeof vk!="integer" || vk<1 || vk>254 || typeof tag!="string" ||
        !tag.len() || tag.len()>6 || typeof title!="string" ||
        !title.len() || title.len()>32 || (options!=null && typeof options!="table")) return 0;
    foreach (c in tag) {
        if (!((c>=65 && c<=90) || (c>=97 && c<=122) || (c>=48 && c<=57) ||
              c==45 || c==95)) return 0;
    }
    foreach (c in title) if (c<32 || c>126) return 0;
    for (local i=14;i<id;i++)
        if (hl2Profiles[i].vk==vk || hl2Profiles[i].tag==tag) return 0;
    local p=clone hl2Profiles[baseId];
    p.baseId<-baseId;
    p.vk<-vk;
    p.tag<-tag;
    p.title<-title;
    if (options!=null) {
        foreach (key in ["cap","wait","delay","damage"])
            if (key in options) p[key]=options[key];
        if ("attack" in options) {
            if (typeof options.attack!="function") return 0;
            p.attack<-options.attack;
        }
    }
    if (typeof p.cap!="integer" || p.cap<1 || p.cap>9999 ||
        !hl2Numeric(p.wait,0.01,60) || !hl2Numeric(p.delay,0.01,120) ||
        !hl2Numeric(p.damage,0.0,100000)) return 0;
    local next=clone hl2Profiles;
    next.push(p);
    if (!hl2WriteCatalog(next)) return 0;
    hl2Profiles=next;
    hl2.phases.push(0);
    hl2.magazines.push(p.cap);
    hl2.next.push(0.0);
    return id;
};

xr.hl2Stop <- function(world)
{
    local h=hl2;
    if (h.blocked && world) {
        local user=world.GetUser();
        if (user) user.SetFireDisablingFlag(false,h.flag);
    }
    h.blocked=false;
    local active=h.index;
    if ("flatTool" in this && flatTool) {
        redux.held=null;
        flatTool=0;
        active=1;
    }
    h.index=0;
    h.armed=false;
    h.reload=-1;
    h.previous=null;
    h.buttons=0;
    h.body=null;
    h.reserve=0;
    if (active) releaseVisual(world);
};

xr.hl2Reset <- function()
{
    hl2Stop(("q_World" in ::getroottable()) ? ::q_World : null);
    hl2.owner=-1;
    hl2.phases.clear();
    hl2.token=0;
    hl2.magazines.clear();
    hl2.next.clear();
    hl2.mines.clear();
    foreach (profile in hl2Profiles) {
        hl2.phases.push(0);
        hl2.magazines.push(profile ? profile.cap : 0);
        hl2.next.push(0.0);
    }
};
xr.hl2Reset();

// F8 reloads only the bridge, not the separate sqrun add-ons. Reuse the
// callbacks and numbering without retaining an old world, weapon or hand.
xr.hl2Restore <- function(previous)
{
    if (!previous || !("addWeapon" in previous) || previous.hl2Profiles.len()<=14) return;
    if (hl2Profiles.len()!=14 || previous.hl2Profiles.len()>20) return;
    for (local i=14;i<previous.hl2Profiles.len();i++) hl2Profiles.push(clone previous.hl2Profiles[i]);
    hl2.owner=previous.hl2.owner;
    hl2.magazines=clone previous.hl2.magazines;
    hl2.phases=("phases" in previous.hl2) ? clone previous.hl2.phases : array(hl2Profiles.len(),0);
    hl2.next=clone previous.hl2.next;
    hl2.mines=clone previous.hl2.mines;
    hl2WriteCatalog(hl2Profiles);
};
if ("dimoboxXR" in ::getroottable()) xr.hl2Restore(::dimoboxXR);

// User.SetFireDisablingFlag owns a bitmask. Remove only our bit for the
// synchronous AllowFire query and keep cutscenes, animation locks, sprint,
// and other gameplay restrictions intact. The normal attack binding sees
// the block between ticks. PCFastAttackKick is a no-op in Redux.
xr.hl2Allow <- function(user)
{
    if (hl2.blocked) user.SetFireDisablingFlag(false,hl2.flag);
    local allowed=user.AllowFire();
    user.SetFireDisablingFlag(true,hl2.flag);
    hl2.blocked=true;
    return allowed;
};

// Use the real CLN material response, destructible hit events, bullet trails
// and penetration handling. Pass a per-pellet damage callback, as Redux does
// for the stock enemy shotgun. Never edit a global weapon template.
xr.hl2Bullet <- function(weapon,owner,origin,dir,damage,range)
{
    local impact=function(c,p,mode) : (owner,dir,damage) {
        local f=dir*(damage*3.0);
        return {
            Damage=::QDamageInfo(damage,EDamageType.IMPACT_PIERCING,owner),
            Force=::CForceInfo(EForceType.POINT,f.X,f.Y,f.Z,p.X,p.Y,p.Z,
                  ::CPhysicsContactInfo.EntityHit(c),::CPhysicsContactInfo.BoneHit(c),
                  ::CPhysicsContactInfo.ChildHit(c))
        };
    };
    local fire=::QWeapon.SpawnBulletFunction(range,impact);
    fire(weapon,0,::Vector(origin),gripOrientation(dir,::Vector(0,0,1)));
};

// Projectiles are ordinary Redux entities with their own collision, fuse,
// owner, splash damage and visuals. Drop animated muzzle overrides on a copy
// so both eyes see the trajectory sampled from the controller (or PC view).
xr.hl2Projectile <- function(weapon,origin,dir,id,alt,damage)
{
    local n=id==7 ? 9 : id==13 ? 12 : id==4 ? 0 : 6;
    local name=id==7 ? "grenaderocket" : id==13 ? "sticky_grenade" :
        id==4 ? (alt ? "proj_plasma_cumulative_1" : "proj_plasma_gun") : "grenade";
    local mode=clone weapon.GetMode(n);
    foreach (key in ["UseSpawnAttachment","UseSpawnAttachmentOffset","UseOwnerSpawnAttachment"])
        if (key in mode) delete mode[key];
    // Stock SpawnProjectile advances the origin by 0.8 m. A surface nearer
    // than that must not allow placement on its far side.
    local near=origin+dir*0.86;
    if (!objectVisible(origin,near,-2)) return false;
    local ctx={};
    if (id==8 || id==3 || id==13)
        ctx.ProjectileVeolcity <- id==8 ? (alt ? 5.0 : 14.0) : id==3 ? 26.0 : 11.0;
    local q=gripOrientation(dir,::Vector(0,0,1));
    local projectile=weapon.SpawnProjectile(name,mode,origin,q,ctx);
    if (!projectile) return false;
    if (id==4) {
        projectile.qm_Template.DirectDamage=alt ? 35.0 : damage;
        projectile.qm_Template.SplashDamage=alt ? 55.0 : 0.0;
        projectile.qm_Template.SplashRange=alt ? 3.5 : 0.0;
        projectile.qm_Template.SplashForce=alt ? 170.0 : 0.0;
    } else {
        projectile.qm_Template.SplashDamage=id==7 ? damage : 90.0;
    }
    if (id==13) hl2.mines.push(projectile.GetId());
    return true;
};

xr.hl2Mines <- function(world,weapon,detonate)
{
    local count=0;
    for (local i=hl2.mines.len()-1;i>=0;i--) {
        local obj=world.GetById(hl2.mines[i]);
        local valid=obj && obj.GetTemplateName()=="sticky_grenade" &&
            obj.qm_Template.SpawnByWeapon==weapon.GetId();
        if (!valid || detonate) hl2.mines.remove(i);
        if (!valid) continue;
        count++;
        if (detonate) obj.DestroySelf();
    }
    return count;
};

// Gravity gun: reuse the existing physics-body validation and velocity cap.
// Keep numeric IDs only. Never pin, reparent, or disable collision on a prop.
xr.hl2Gravity <- function(world,pc,origin,dir,hold,launch)
{
    local h=hl2;
    if (!hold && !launch) { h.body=null;return false; }
    if (!h.body) {
        local hit=meleeRay(origin,origin+dir*6.0);
        if (!hit || hit.oid<0 || hit.oid==pc.id) return false;
        local e=::CPhysicsContactInfo.EntityHit(hit.trace);
        if (::CEntity.IsNull(e)) return false;
        h.body={oid=hit.oid,id=e.GetId()};
    }
    local obj=objectBody(world,h.body);
    if (!obj) {h.body=null;return false;}
    local p=::Vector(obj.GetCenterOfMass());
    local mass=::CEntity.GetMass(h.body.id,-1);
    if (mass<=0.0 || mass>95.0 || p.DistanceSq(origin)>49.0 ||
        !objectVisible(origin,p,h.body.oid)) {h.body=null;return false;}
    if (launch) {
        objectVelocity(obj,dir*22.0,22.0);
        h.body=null;
    } else {
        local target=origin+dir*1.65;
        if (!objectVisible(origin,target,h.body.oid)) {h.body=null;return false;}
        objectVelocity(obj,(target-p)*9.0,9.0);
    }
    return true;
};

// Track local hand travel to exclude locomotion, and world travel to
// exclude a pure head turn. Sweep the shaft between distinct Touch samples.
// Sample the shaft radius and the actual bent tip, not only the line
// travelled between frames. A horizontal swing may start inside a collider.
xr.hl2Reach <- function(data) {
    return data.hl2==9 ? 0.5243 : 0.4346;
};
xr.hl2Contact <- function(origin,start,dir,up,reach) {
    local right=dir.Cross(up);
    if(right.LengthSq()<0.01){
        up=::fabs(dir.Z)>0.9 ? ::Vector(0,1,0) : ::Vector(0,0,1);
        right=dir.Cross(up);
    }
    right.Normalize();
    foreach(off in [::Vector(),right*0.065,right*(-0.065),up*0.065,up*(-0.065)]){
        local hit=meleeRay(start+off,start+off+dir*reach,true);
        if(!hit)continue;
        if(hit.oid<0 || !objectVisible(origin,hit.point,hit.oid))return null;
        return hit;
    }
    return null;
};
// A trace starting inside an enemy shape can miss it completely. Probe
// the moving shaft from outside and require a contact on the actual arc.
xr.hl2Overlap <- function(origin,old,start,end,tip,owner){
    foreach (p in [start,(start+end)*0.5,end,tip,(old.tip+tip)*0.5]){
        local ray=p-origin;
        if(ray.LengthSq()<0.0001)continue;
        ray.Normalize();
        local hit=meleeRay(origin,p+ray*0.055,true);
        if(!hit || hit.oid<0 || hit.oid==owner)continue;
        local point=hit.point;
        if(objectDistanceSq(point,start,end)>0.0081 &&
           objectDistanceSq(point,end,tip)>0.0081 &&
           objectDistanceSq(point,old.tip,tip)>0.0081 &&
           objectDistanceSq(point,old.start,start)>0.0081)continue;
        if(objectVisible(origin,point,hit.oid) && objectVisible(start,point,hit.oid))return hit;
    }
    return null;
};
xr.hl2Swing <- function(data,now,origin,view,dir,owner,ready)
{
    local old=hl2.previous;
    hl2.previous=null;
    if (data.flat) return null;
    local hand=data.hands[data.mainHand];
    if (old && old.seq==data.seq) {hl2.previous=old;return null;}
    local start=origin+view.MulByVector(hand.pos);
    local reach=hl2Reach(data);
    local localUp="up" in hand ? hand.up : ::Vector(0,0,1);
    local hook=data.hl2==9 ? -0.16256 : 0.0;
    local localEnd=hand.pos+hand.dir*reach+localUp*hook;
    local tip=origin+view.MulByVector(localEnd);
    hl2.previous={seq=data.seq,time=now,start=start,tip=tip,origin=origin,
                  localEnd=localEnd,side=data.mainHand};
    if (!ready || !old || old.side!=data.mainHand) return null;
    local dt=now-old.time;
    if (dt<0.001 || dt>0.10) return null;
    local a=view.MulByVector(localEnd-old.localEnd);
    local b=tip-old.tip-(origin-old.origin);
    local speed=a.Length()/dt;
    if (speed<0.95 || speed>22.0 || b.Length()<0.95*dt || a.Dot(b)<0.6*a.Length()*b.Length())
        return null;
    local up=view.MulByVector(localUp);
    local contact=hl2Contact(origin,start,dir,up,reach+0.035);
    if(contact && contact.oid!=owner)return contact;
    if(hook!=0.0){
        contact=meleeRay(start+dir*reach,tip,true);
        if(contact && contact.oid>=0 && contact.oid!=owner && objectVisible(origin,contact.point,contact.oid)
           && objectVisible(start,contact.point,contact.oid))return contact;
    }
    for (local i=0;i<=6;i++) {
        local t=1.0-i/6.0;
        local hit=meleeRay(old.start+(old.tip-old.start)*t,start+(tip-start)*t,true);
        if (hit && hit.oid>=0 && hit.oid!=owner && objectVisible(origin,hit.point,hit.oid)
            && objectVisible(start,hit.point,hit.oid))return hit;
    }
    return hl2Overlap(origin,old,start,start+dir*reach,tip,owner);
};

xr.hl2Strike <- function(world,pc,hit,dir,id,hand)
{
    if (!hit || hit.oid==pc.id) return false;
    local obj=hit.oid>=0 ? world.GetById(hit.oid) : null;
    if (!obj || !obj.qm_Activated || !("ApplyDamage" in obj)) return false;
    if (obj.IsOfType(EObjectType.TYPE_AGENT) && (!obj.HasTag("enemy") || obj.IsDying())) return false;
    if ("qm_oidOwner" in obj && obj.qm_oidOwner==pc.id)return false;
    local entity=::CPhysicsContactInfo.EntityHit(hit.trace);
    if (::CEntity.IsNull(entity))return false;
    objectPulse(hand);
    local p=hit.point, f=dir*45.0;
    local impulse=::CForceInfo(EForceType.POINT,f.X,f.Y,f.Z,p.X,p.Y,p.Z,
        entity,::CPhysicsContactInfo.BoneHit(hit.trace));
    local type=id==12 ? EDamageType.ELECTRICITY : EDamageType.IMPACT_MELEE;
    obj.ApplyDamage(::QDamageInfo(hl2Profiles[id].damage,type,pc.id),impulse,true);
    return true;
};

// Invoke a local mod once per accepted trigger. A false result cancels the
// staged rays as well as the shot event and EP charge. No callback captures
// the native weapon handle. Directions are relative to the world, in metres.
xr.hl2CustomAttack <- function(weapon,owner,start,dir,view,data,spec,alt)
{
    local rays=[], valid=hl2Numeric;
    local up=::Vector(0,0,1);
    if (!data.flat && "up" in data.hands[data.mainHand])
        up=view.MulByVector(data.hands[data.mainHand].up);
    local basis=gripOrientation(dir,up);
    local ctx={
        index=data.hl2, baseId=spec.baseId, owner=owner, alt=alt, flat=data.flat,
        ammo=ammo, reserve=hl2.reserve, damage=spec.damage,
        origin=::Vector(start), dir=::Vector(dir),
        right=basis.MulByVector(::Vector(1,0,0)), up=basis.MulByVector(::Vector(0,0,1)),
        bullet=function(direction=null,amount=null,range=150.0) : (rays,valid) {
            if (amount==null) amount=damage;
            local v=::Vector(direction==null ? dir : direction);
            if (rays.len()>=64 || !valid(amount,0.0,100000) || !valid(range,0.01,1000) ||
                !valid(v.LengthSq(),0.000001,10000)) throw "invalid bullet";
            v.Normalize();
            rays.push({dir=v,damage=amount,range=range});
            return true;
        }
    };
    try {
        local attack=spec.attack;
        if (attack(ctx)==false) return false;
    } catch (e) {
        if (!hl2.warned) ::print("Dimobox weapon "+spec.tag+" failed: "+e+"\n");
        hl2.warned=true;
        return false;
    }
    foreach (r in rays) hl2Bullet(weapon,owner,start,r.dir,r.damage,r.range);
    return true;
};

xr.hl2Attack <- function(world,pc,data,origin,view,dir,id,alt,sweep)
{
    local spec=profileFor(data.hl2);
    local hand=data.mainHand;
    local start=origin;
    if (!data.flat) {
        start=origin+view.MulByVector(data.hands[hand].pos);
        if (!objectVisible(origin,start,sweep ? sweep.oid : -2)) return false;
    }
    if (id==9 || id==12) {
        local hit=sweep;
        if(!hit && data.flat)hit=meleeRay(start,start+dir*1.65);
        if(!hit && !data.flat){
            local h=data.hands[hand],up="up" in h ? view.MulByVector(h.up) : ::Vector(0,0,1);
            // Trigger attacks use the controller pointer, even with the
            // grip upright. Limit reach and recheck visibility at contact.
            local thrust="aim" in data && data.aim ? view.MulByVector(data.aim) : dir;
            hit=hl2Contact(origin,start,thrust,up,1.15);
            if(!hit)hit=hl2Contact(origin,start,dir,up,hl2Reach(data)+0.05);
            if(hit)dir=thrust;
        }
        hl2Strike(world,pc,hit,dir,id,hand);
        return true;
    }
    if(!data.flat && "laser" in data && id<=7){
        local h=data.hands[hand],right=h.dir.Cross(h.up);
        if(right.LengthSq()<0.1)return false;
        right.Normalize();
        local up=right.Cross(h.dir);
        local tip=start+view.MulByVector(right*data.laser.X+h.dir*data.laser.Y+up*data.laser.Z);
        if(!objectVisible(start,tip,-2) || !objectVisible(origin,tip,-2))return false;
        start=tip;
    }
    if (id==11) {
        // There are no antlions in Redux. Use its native positional alarm
        // and a visible energy burst where the thrown lure lands.
        local hit=meleeRay(start,start+dir*16.0);
        local p=hit ? hit.point : start+dir*16.0;
        ::QAICommon.StartCombatInRange(11.0,p,false,"",false,true);
        world.fireAndForgetEffectFromCache("fx_plasmagun_exp",{Position=p, Orientation=::Quaternion()});
        return true;
    }
    local inventory=world.GetPC().GetInventory();
    local weapon=inventory.GetItem(id==4 ? "W2" : "W1");
    if (!weapon) return false;
    if ("attack" in spec) {
        local cln=inventory.GetItem("W1");
        return cln && hl2CustomAttack(cln,pc.id,start,dir,view,data,spec,alt);
    }
    if (id==13) {
        local count=hl2Mines(world,weapon,alt);
        if (alt) return count>0;
        if (count>=3) return false;
    }
    if (data.hl2==56) return hl2Projectile(weapon,start,dir,3,true,spec.damage);
    if (id==7 || id==8 || id==13 || id==4 || (id==3 && alt))
        return hl2Projectile(weapon,start,dir,id,alt,spec.damage);
    if (id==5 || data.hl2==50) {
        local q=gripOrientation(dir,::Vector(0,0,1));
        local count=data.hl2==50 ? 6 : alt ? 12 : 7;
        for (local i=0;i<count;i++) {
            local angle=i*2.39996323;
            local spread=::sqrt(i.tofloat()/count)*(alt ? 0.13 : 0.095);
            local pellet=::Vector(::cos(angle)*spread,1,::sin(angle)*spread);
            pellet.Normalize();
            hl2Bullet(weapon,pc.id,start,q.MulByVector(pellet),spec.damage,45.0);
        }
    } else {
        hl2Bullet(weapon,pc.id,start,dir,spec.damage,id==6 ? 240.0 : 150.0);
    }
    return true;
};

xr.hl2Display <- function(stats,pool,spec)
{
    local h=hl2;
    local count=spec.cap ? stats.GetCounter(pool).tointeger() : 0;
    if (count<0) count=0;
    local loaded=h.magazines[h.index];
    ammo=loaded<count ? loaded : count;
    h.reserve=count-ammo;
    ammoFraction=gauge(ammo,spec.cap,1000,0);
};

xr.hl2Reload <- function(now)
{
    hl2.reload=0;
    hl2.until=now+profileFor(hl2.index).delay;
    hl2.reloadCount++;
};

// 0 ready, 1 magazine removed / cylinder open, 2 cycle or close.
// The echoed token makes an operation idempotent across repeated file samples.
xr.handLoad <- function(key,id,cmd,stats,pool,spec)
{
    local h=hl2, phase=h.phases[key], token=cmd & 128, action=cmd & 112;
    if (!action || token==h.token) return;
    h.token=token;
    if (action==16 && id<=4 && phase!=1) {
        h.magazines[key]=0;
        h.phases[key]=1;
    } else if (action==32 && h.reserve>0 && ammo<spec.cap &&
               ((id<=4 && phase==1) || id>=5)) {
        local n=spec.cap-ammo;
        if (n>h.reserve) n=h.reserve;
        if (id==5) n=1;
        h.magazines[key]=ammo+n;
        h.phases[key]=(id<=3 || (id==5 && (phase==2 || !ammo))) ? 2 : 0;
        h.reloadCount++;
    } else if (action==64 && ((phase==2 && ammo>0) || (id==2 && phase==1))) h.phases[key]=0;
    hl2Display(stats,pool,spec);
};

xr.hl2Update <- function(world,pc,data,now)
{
    local key=data.hl2, h=hl2, spec=profileFor(key);
    // Reuse the base firing mode and reserve pool, but key the clip, cooldown
    // and reload by the add-on ID so two variants never share a magazine.
    local id=("baseId" in spec) ? spec.baseId : key;
    local user=world.GetUser(), actor=world.GetPC(), stats=actor.GetStats();
    local weapon=actor.GetWeapon(), slot=weaponSlot(weapon);
    if (slot<1 || !weaponReady(user,weapon) || user.qm_UsingStationaryGun ||
        actor.GetPrivateVal("weapons_locked") || user.qm_PlayerControlsDevice!=-1) {
        hl2Stop(world);
        return false;
    }
    local entity=weapon.GetEntity();
    if (::CEntity.IsNull(entity)) {hl2Stop(world);return false;}
    if (h.owner!=pc.id) {
        hl2Reset();
        h.owner=pc.id;
    }
    while(h.phases.len()<=key){
        local p=profileFor(h.phases.len());
        h.phases.push(0);h.magazines.push(p?p.cap:0);h.next.push(0.0);
    }
    if (h.index!=key || !eq.visual || eq.visual.id!=weapon.GetId() || eq.visual.entity!=entity.GetId()) {
        releaseFire(world);
        finishCut(world);
        releaseVisual(world);
        user.PCFireStop(1);
        user.PCFireStop(2);
        h.index=key;
        h.previous=h.body=null;
        h.reload=-1;
        h.armed=false;
        h.buttons=0;
        eq.visual={id=weapon.GetId(),entity=entity.GetId(),parentId=0,
                   pos=null,rot=null,hidden=true};
        eq.pending=eq.holsterId=-1;
    }
    local allowed=hl2Allow(user);
    entity.SetVisible(false);
    gunHidden=bladeHidden=false;
    equipped=slot;
    lastSelection=eq.selectId=data.selectId;
    modeMask=modeCurrent=0;
    equipmentStats(user,actor,null,-1,data,now);
    local pool=id==4 ? "EP2" : "EP1";
    hl2Display(stats,pool,spec);
    if (!allowed || terminalState || user.qm_upgradeMachineActive ||
        (!data.flat && !data.hands[data.mainHand].valid)) {
        h.armed=false;
        h.previous=h.body=null;
        h.reload=-1;
        return true;
    }
    local manual=!data.flat && id<=7 && (data.hl2Buttons & 8);
    local buttons=data.hl2Buttons & 7;
    h.manual=manual ? true : false;
    if (manual) h.reload=-1;
    else if (data.flat) h.phases[key]=0;
    if (!buttons) h.armed=true;
    if (!h.armed) return true;
    local press=buttons & ~h.buttons;
    h.buttons=buttons;
    if (manual && (data.hl2Buttons & 112)) {
        handLoad(key,id,data.hl2Buttons,stats,pool,spec);
        return true;
    }
    if (!data.flat && h.phases[key]!=0) {
        if (press & 3) h.emptyCount++;
        return true;
    }
    local origin=::Vector(world.qm_CachedCameraPos);
    local view=::Quaternion(world.qm_CachedCameraOrientation);
    local axis=data.flat ? ::Vector(0,1,0) : data.hands[data.mainHand].dir;
    local dir=view.MulByVector(axis);
    dir.Normalize();
    local ready=now>=h.next[key];
    if (id==10) {
        local hold=(buttons & 2)!=0, launch=ready && (press & 1);
        local prior=h.body;
        if (hl2Gravity(world,pc,origin,dir,hold,launch)) {
            if (launch || !prior) {
                shots++;
                objectPulse(data.mainHand);
                if (launch) h.next[key]=now+spec.wait;
            }
        }
        return true;
    }
    local sweep=(id==9 || id==12) ? hl2Swing(data,now,origin,view,dir,pc.id,ready) : null;
    local alt=key<32 && (press & 2) && ("attack" in spec || id==3 || id==4 || id==5 || id==8 || id==13);
    local primary=(press & 1) || ((buttons & 1) && (key==48 || key==49 || (id==3 && key!=38 && key!=56 && (key<51 || key>54)) || id==4 || id==9 || id==12)) || sweep;
    local special=alt && (id==3 || id==4 || id==13);
    if (h.reload>=0) {
        if ((id==5 && ammo && (primary || alt)) || special) {
            h.reload=-1;
        } else if (now<h.until) {
            h.reload=gauge(spec.delay-(h.until-now),spec.delay,1000,0);
            return true;
        } else {
            // The magazine is a view into the shared EP pool, not additional
            // ammunition. Only firing removes rounds from the player's stats.
            h.reload=-1;
            local room=spec.cap-ammo;
            local n=room<h.reserve ? room : h.reserve;
            if (id==5 && n>1) n=1;
            h.magazines[key]=ammo+n;
            hl2Display(stats,pool,spec);
            if (id==5 && ammo<spec.cap && h.reserve>0 && !primary && !alt) {
                hl2Reload(now);
                return true;
            }
        }
    }
    if (!ready) return true;
    if (!manual && !special && spec.cap && h.reserve && ammo<spec.cap &&
        ((press & 4) || !ammo)) {
        hl2Reload(now);
        return true;
    }
    if (!primary && !alt) return true;
    local cost=spec.cap ? 1 : 0;
    if (special) cost=id==13 ? 0 : 10;
    if (id==5 && alt) cost=2;
    if (cost>(special ? ammo+h.reserve : ammo)) {
        if (press & 3) h.emptyCount++;
        return true;
    }
    h.next[key]=now+(special && id!=13 ? 1.0 : spec.wait);
    if (!hl2Attack(world,pc,data,origin,view,dir,id,alt,sweep)) {
        if ((press & 3) && !("attack" in spec)) h.emptyCount++;
        return true;
    }
    shots++;
    if (cost) {
        if (!actor.IsImmortal()) stats.SubFrom(pool,cost);
        if (!special) h.magazines[key]=ammo-cost;
        if (manual && id==5) h.phases[key]=2;
        hl2Display(stats,pool,spec);
    }
    return true;
};

xr.hl2Game <- function(world,pc,data,now)
{
    if (!data || !("hl2" in data) || data.hl2<=0 || !profileFor(data.hl2) ||
        !("hl2Buttons" in data) || data.hl2Buttons<0 || !("flat" in data) ||
        data.hl2Buttons>(data.flat ? 7 : 255) ||
        (data.hl2Buttons>7 && !(data.hl2Buttons & 8))) {
        hl2Stop(world);
        return false;
    }
    try {return hl2Update(world,pc,data,now);}
    catch (e) {
        if (!hl2.warned) ::print("Dimobox arsenal: "+e+"\n");
        hl2.warned=true;
        hl2Stop(world);
        return false;
    }
};
