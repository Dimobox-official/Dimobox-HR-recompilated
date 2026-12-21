// Experimental sandbox hosted by Redux. Only explicitly requested arenas
// are changed. Keep IDs across frames, never Havok handles or game objects.
xr.reduxMaps <- { [1]="dlc0_pad_surv", [2]="dlc0_hall_surv",
                  [15]="dlc0_pad_surv", [16]="dlc0_pad_surv" };
xr.reduxQuick <- ["barrel_pressure", "barrel_battery_01_big", "air_grille_01_b",
                  "dlc_gorilla_melee_1", "dlc_bird_saw_1"];
xr.reduxCars <- ["hover_taxi_01_a","hover_police_01_a","hover_sportling_01_a"];
// Successful creation is not sufficient for an agent. Campaign AI can
// fault on the next update when its zone / guard point doesn't exist
// (e.g. gorilla_grenadier_jet_1 requires actionpoint_guard_000).
// Use names, not catalog positions. Only enable independently tested
// variants here. Model previews are separate and run no campaign AI.
xr.reduxArenaNPCs <- {};
foreach (key in [
    "dlc_bird_bomb_1","dlc_bird_bomb_2","dlc_bird_saw_1","dlc_bird_saw_2",
    "dlc_gorilla_grenadier","dlc_gorilla_melee_1","dlc_gorilla_melee_2","dlc_gorilla_slim_1",
    "dlc_trooper_heavy","dlc_trooper_melee","dlc_trooper_ranged_1","dlc_trooper_shotgun",
    "dlc1_bird_bomb_1","dlc1_bird_bomb_2","dlc1_bird_heli","dlc1_bird_saw",
    "dlc1_cyborg_heavy","dlc1_cyborg_light","dlc1_cyborg_melee","dlc1_cyborg_shotgun",
    "dlc1_gorilla_armoured","cyborg_heavy_1","cyborg_heavy_2","cyborg_light_1",
    "cyborg_light_2","cyborg_melee_1","cyborg_shotgun_1","cyborg_shotgun_2",
    "gorilla_melee_1","gorilla_melee_2","gorilla_slim_1","gorilla_grenadier",
    "bird_1","bird_bomb","bird_bomb_1","bird_bomb_2","bird_bomb_3","bird_bomb_4",
    "bird_bomb_jet","bird_saw","bird_saw_1","bird_saw_2","bird_saw_3",
    "bird_saw_jet_2","bird_saw_jet_3","bulli","cleaning_robot","concrete_mixer",
    "civilian","civilian_chick","civilian_cleaner","civilian_fatty","civilian_kazaam"
]) xr.reduxArenaNPCs[key] <- true;
// Test and legacy variants without direct references in retail level scripts.
// Reuse the retail keys so sorting and command IDs remain stable.
xr.reduxCut <- { chick_test_01_a=true, kazaam_test_01_a=true };
foreach (key in [
    "gorilla_melee_test","gorilla_melee_color_1","gorilla_melee_color_2",
    "gorilla_melee_color_3","gorilla_melee_color_4","gorilla_melee_color_5",
    "zombie_1","zombie_2","zombie_3","zombie_fast_1","zombie_fast_2",
    "zombie_spitter_1","zombie_spitter_2","zombie_suicider_1","zombie_suicider_2"
]) {
    xr.reduxArenaNPCs[key] <- true;
    xr.reduxCut[key] <- true;
}
xr.redux <- { map=0, id=0, result=0, pending=0, requested=0.0, epoch=-1,
              objects=[], serial=0, held=null, vehicle=null, reason=0, error="" };
if ("dimoboxXR" in ::getroottable() && "redux" in ::dimoboxXR) {
    // sqrun/F8 can refresh the input bridge while a map is open.
    xr.redux=::dimoboxXR.redux;
    if (!("vehicle" in xr.redux)) xr.redux.vehicle <- null;
    if (!("reason" in xr.redux)) xr.redux.reason <- 0;
    xr.redux.epoch=xr.generation;
}

// State belongs to this survival arena. No global cvar or faction table is changed.
if (!("fly" in xr.redux)) {
    xr.redux.fly <- false;
    xr.redux.mask <- null;
    xr.redux.actorId <- -1;
}
xr.flatTool <- 0;

xr.reduxTarget <- function(world,disable)
{
    local actor=world.GetPC();
    if (!actor || !actor.GetAI()) return false;
    local reputation=actor.GetAI().GetReputation();
    if (!reputation) return false;
    if (disable) {
        if (redux.mask==null || redux.actorId!=actor.GetId()) {
            redux.mask=reputation.qm_Affiliation;
            redux.actorId=actor.GetId();
        }
        reputation.qm_Affiliation=0;
    } else {
        if (redux.mask==null || redux.actorId!=actor.GetId()) return false;
        reputation.qm_Affiliation=redux.mask;
        redux.mask=null;
    }
    reputation.SetVisibilityMasks(actor);
    if (disable) foreach (ref in redux.objects) {
        if (!ref.npc) continue;
        local npc=reduxOwned(world,ref);
        if (!npc || !npc.GetAI()) continue;
        local ai=npc.GetAI();
        ai.NotifyVanished(actor.GetId());
        if (ai.GetTarget()==actor.GetId()) ai.ClearTarget();
    }
    return true;
};

// PC equipment uses the regular weapon visibility and fire lock, but never
// allocates an arsenal slot or requires an imported model.
xr.reduxFlatTool <- function(world,pc,data)
{
    local actor=world.GetPC(),user=world.GetUser(),w=actor.GetWeapon();
    if (!w || !w.qm_Equipped || ::CEntity.IsNull(w.GetEntity())) {hl2Stop(world);return;}
    local e=w.GetEntity(),h=hl2;
    if (flatTool!=data.tool || !eq.visual || eq.visual.id!=w.GetId() || eq.visual.entity!=e.GetId()) {
        hl2Stop(world);
        releaseFire(world);
        user.PCFireStop(1);
        user.PCFireStop(2);
        flatTool=data.tool;
        eq.visual={id=w.GetId(),entity=e.GetId(),parentId=0,pos=null,rot=null,hidden=true};
    }
    e.SetVisible(false);
    user.SetFireDisablingFlag(true,h.flag);
    h.blocked=true;
    local buttons=data.hl2Buttons & 3;
    if (!buttons) h.armed=true;
    local pressed=buttons & ~h.buttons;
    h.buttons=buttons;
    if (!h.armed) return;
    local view=reduxView(world,data);
    if (flatTool==1) {
        if (pressed & 2) { if (redux.held) reduxTool(world,pc,view,12); }
        else if (!(buttons & 1)) redux.held=null;
        else if ((pressed & 1) && !redux.held) reduxTool(world,pc,view,8);
    } else if (pressed & 1) reduxTool(world,pc,view,9);
    else if (pressed & 2) reduxTool(world,pc,view,13);
};

xr.reduxReset <- function()
{
    redux.fly=false;
    redux.mask=null;
    redux.actorId=-1;
    redux.map=redux.pending=0;
    redux.held=null;
    redux.vehicle=null;
    redux.objects=[];
    redux.epoch=-1;
};

xr.reduxEnter <- function(world)
{
    local c=world.GetUser().qm_SurvivalMode;
    if (!c) return false;
    // This instance is also the game's guard against campaign saves.
    // Leave it registered. Never edit the shared survival template.
    // QScriptObject caches its activation/update closures during SpawnAgent.
    c.qm_ScriptActivate=null;
    c.qm_ScriptUpdate=function(){};
    local t=c.qm_Template;
    t.OnLevelStarted <- function(){ ::q_World.GetUser().InitWeaponModes(); };
    t.OnEnemyKilledBonus <- function(enemy,bonus){};
    t.OnEnemyKilled <- [];
    t.OnResurrectedEnemyKilled <- [];
    t.EnemiesDamageReceivedMultiplier <- 1.0;
    t.PlayerDamageReceivedMultiplier <- 1.0;
    t.WaveInProgress <- false;
    t.SurvivalPoints <- 0;
    redux.map=redux.pending;
    redux.pending=0;
    redux.epoch=generation;
    redux.result=1;
    foreach (name in ["updater","animatix"]) {
        local hud=c.GetObjectByName(name);
        if (hud && hud.qm_Activated) hud.Deactivate();
    }
    return true;
};

xr.reduxView <- function(world,data)
{
    local eye=::Vector(world.qm_CachedCameraPos);
    local q=::Quaternion(world.qm_CachedCameraOrientation);
    local dir=::Vector(0,1,0);
    if (!data.flat && "hands" in data && data.hands[data.mainHand].valid)
        dir=data.hands[data.mainHand].dir;
    dir=q.MulByVector(dir);
    dir.Normalize();
    return {eye=eye,dir=dir};
};

xr.reduxRefuse <- function(message,reason=0)
{
    redux.error=message;
    redux.reason=reason;
    return false;
};

// Native spawn points use QPhysic.GetSafePosition for ground creatures.
// Place other objects in front of the camera, stopping short of geometry.
xr.reduxPlace <- function(view,t,npc)
{
    local a=view.eye, d=view.dir;
    // A downward hand ray or a steep camera pitch can hit the floor
    // directly under the player. Keep a safe horizontal spawning distance.
    if ((npc && !t.IsFlyer && (d.Z < -0.22 || d.Z>0.42)) || d.Z < -0.70 || d.Z>0.85) {
        d=::Vector(d.X,d.Y,0);
        if (d.LengthSq()<0.00001) d=::Vector(0,1,0);
        else d.Normalize();
    }
    local radius=npc && t.Radius ? t.Radius : 0.45;
    local distance=npc ? 6.0+radius : 3.6;
    local hit=meleeRay(a,a+d*distance);
    if (hit) distance=(hit.point-a).Length()-radius-0.18;
    if (distance<1.0+radius) { redux.error="aim obstructed"; return null; }
    local p=a+d*distance;
    if (npc && !t.IsFlyer) {
        local floor=::QPhysic.Trace(p.X,p.Y,p.Z,p.X,p.Y,p.Z-9.0,
                 EPhysicsLayer.EPL_LevelStatic | EPhysicsLayer.EPL_LevelStaticObstacles,false);
        if (!floor.Hit) { redux.error="no floor below NPC"; return null; }
        p=::Vector(::CPhysicsContactInfo.HitPos(floor));
        if (redux.map>=15) {
            // Imported navmeshes cover only part of the traversable surfaces.
            p.Z+=0.12;
            t.DieIfNoNavMesh <- false;
        } else {
            local safe=::QPhysic.GetSafePosition(p.X,p.Y,p.Z+0.12,radius);
            if (::QPhysic.GetSafePositionFailed(safe)) { redux.error="no safe position"; return null; }
            p=::Vector(safe);
        }
        if (p.DistanceSq(a)<(radius+1.0)*(radius+1.0)) {redux.error="too close to player";return null;}
    }
    return p;
};

xr.reduxOwned <- function(world,ref)
{
    local o=world.GetById(ref.oid);
    if (!o || o.IsDestroyed() || o.IsPC() ||
        o.GetPrivateValNotSaveable("dimobox_created")!=ref.token) return null;
    return o;
};

xr.reduxTemplate <- function(name)
{
    local tm=::q_Templates;
    // Survival spawners depend on the round controller. Give their normal
    // pickup object to the arena directly, without a respawn timer.
    if (name=="survival_item_hp") name="hp_large";
    if (name=="survival_item_energy") name="energy_large";
    // Missing templates can raise a blocking engine dialog. Query the
    // lazy file index before asking Redux to flatten a selected template.
    if (!tm.HasTemplate(name) && !tm.GetTemplateFile(name)) return reduxRefuse("unknown template "+name);
    local t=tm.CreateFlattenTemplate(name);
    if (!t || !("Type" in t)) return reduxRefuse("abstract template "+name);
    local kind=t.Type, npc=kind==EObjectType.TYPE_AGENT;
    if (npc && (("IsPlayer" in t && t.IsPlayer) || !("Model" in t) ||
        typeof t.Model!="string" || t.Model=="")) return reduxRefuse("no NPC model "+name);
    // The legacy zombie template throws during native creation.
    // Keep retail limbs, collision, sound and animations. Copy only the
    // individual variant's gameplay parameters onto a fresh agent.
    if (npc && name in reduxCut && name.find("zombie_")==0) {
        local old=t;
        t=reduxTemplate("zombie_redux");
        if (!t || t.Type!=EObjectType.TYPE_AGENT || t.Model!="m_zombie_redux")
            return reduxRefuse("missing Redux zombie rig "+name);
        t.Stats <- old.Stats;
        if (old.Speed) t.Speed <- old.Speed;
        if (old.AIDefaults) {
            t.AIDefaults <- clone t.AIDefaults;
            foreach (k,v in old.AIDefaults) t.AIDefaults[k] <- v;
        }
        if (old.Equipment) t.Equipment <- old.Equipment;
        if (name.find("zombie_suicider")==0) {
            t.Objects <- old.Objects;
            t.Private <- old.Private;
            t.Events <- old.Events;
            t.CrawlingAI <- old.CrawlingAI;
        }
    }
    if ((kind==EObjectType.TYPE_DESTRUCTABLE || kind==EObjectType.TYPE_PLACEABLE ||
         kind==EObjectType.TYPE_ITEM || kind==EObjectType.TYPE_ANIMATED_SYSTEM) &&
        (!t.Mesh || t.Mesh=="" || t.Mesh=="data/items/editor/empty_mesh") &&
        (!t.Model || t.Model=="") && (!t.Objects || t.Objects.len()==0))
        return reduxRefuse("empty base template "+name);
    if (kind==EObjectType.TYPE_ENTITY || kind==EObjectType.TYPE_DUMMY ||
        kind==EObjectType.TYPE_PROJECTILE || kind==EObjectType.TYPE_WEAPON ||
        (kind==EObjectType.TYPE_SCRIPT_OBJECT && t.WeaponModel)) {
        // Raw entity loaders have no object ID. Give the preview a real
        // QItem owner so cleanup can release every attached entity.
        local model=kind==EObjectType.TYPE_ENTITY ? name : t.Model;
        if (kind==EObjectType.TYPE_SCRIPT_OBJECT) model=t.WeaponModel;
        local mesh=t.Mesh;
        if ((!model || model=="") && (!mesh || mesh=="")) return reduxRefuse("no display mesh "+name);
        t=tm.CreateFlattenTemplate("item");
        if (model && model!="") t.Model <- model;
        else t.Mesh <- mesh;
        t.Pickable <- false;
    } else if (kind==EObjectType.TYPE_ACTIONPOINT) {
        if (!t.Extend || t.Extend.tolower()!="enviro_group" || !t.Objects || !t.Objects.len())
            return reduxRefuse("no scenery group "+name);
    } else if (kind==EObjectType.TYPE_REMAINS) {
        // Most effects here only support transferring an existing agent.
        // Only independent ragdoll templates can be loaded on their own.
        if (!t.SkinnedMesh || t.SkinnedMesh=="" || !t.Ragdoll || t.Ragdoll=="" || "Creator" in t)
            return reduxRefuse("requires a parent creature "+name);
    } else if (kind==EObjectType.TYPE_ANIMATED_SYSTEM) {
        if (!t.Physic || t.Physic=="" || !t.Skeleton || !t.BlendTreeDefinition)
            return reduxRefuse("incomplete animated object "+name);
    } else if (!npc && kind!=EObjectType.TYPE_DESTRUCTABLE && kind!=EObjectType.TYPE_PLACEABLE &&
               kind!=EObjectType.TYPE_ITEM && kind!=EObjectType.TYPE_LIGHT &&
               kind!=EObjectType.TYPE_FLARE && kind!=EObjectType.TYPE_EMITTER)
        return reduxRefuse("unsupported type "+kind+" "+name);
    if (t.Model && t.Model!="" && (!tm.HasTemplate(t.Model) && !tm.GetTemplateFile(t.Model)))
        return reduxRefuse("missing model "+t.Model);
    return t;
};

// Retail scripts include objects for which no data was shipped (e.g.
// chest01). InitializePhysicSystem / CreateSkeleton can fault in native
// code before Squirrel gets an object to check. Query the game's virtual
// filesystem, including packed resources, before invoking either loader.
xr.reduxHasAsset <- function(path,ext,cache)
{
    if (typeof path=="array") {
        // QEntityLoader randomly chooses one of these at creation time.
        if (!path.len()) return false;
        foreach (variant in path)
            if (!reduxHasAsset(variant,ext,cache)) return false;
        return true;
    }
    if (typeof path!="string" || path=="") return false;
    local file=path.tolower()+ext;
    if (cache && file in cache) return cache[file];
    local ok=::QFileSystem.Exist(file);
    if (cache) cache[file] <- ok;
    return ok;
};

xr.reduxSpawnError <- function(t,name,cache=null)
{
    if (t.Type==EObjectType.TYPE_AGENT) {
        if (!(name in reduxArenaNPCs)) return "unverified arena AI";
        // The imported arenas replace Pad's authored patrol points and
        // flyer zones. Keep the independent gorilla_grenadier available.
        if (redux.map>=15 && (name=="dlc_gorilla_grenadier" || name=="bird_1"))
            return "requires arena markers";
    }
    return reduxAssetError(t,cache);
};

xr.reduxAssetError <- function(t,cache=null)
{
    local npc=t.Type==EObjectType.TYPE_AGENT;
    if (npc && (!("Model" in t) || typeof t.Model!="string" || t.Model==""))
        return "invalid model";
    if ("Model" in t && t.Model && t.Model!="") {
        // Agents and item previews load a separate entity template.
        t=::q_Templates.CreateFlattenTemplate(t.Model);
        if (!t || !("Type" in t) || t.Type!=EObjectType.TYPE_ENTITY)
            return "invalid model";
    }
    if ("Physic" in t && t.Physic && t.Physic!="" && !reduxHasAsset(t.Physic,".hkt",cache))
        return "missing physics";
    if ("Mesh" in t && typeof t.Mesh=="table") t=t.Mesh;
    if (npc && (!("Mesh" in t) || !t.Mesh || t.Mesh=="") &&
        (!("SkinnedMesh" in t) || !t.SkinnedMesh || t.SkinnedMesh==""))
        return "missing mesh";
    if ("Mesh" in t && t.Mesh && t.Mesh!="") {
        local skinned="EntityType" in t && t.EntityType==::QEntityLoader.ENTITY_TYPE_SKINNED_MESH;
        if (!reduxHasAsset(t.Mesh,skinned ? ".rhsm" : ".rhm",cache))
            return "missing mesh";
        if (!skinned && "MeshPhysic" in t && t.MeshPhysic &&
            (!("Physic" in t) || !t.Physic || t.Physic=="") &&
            !reduxHasAsset(t.Mesh,".mopp",cache))
            return "missing collision mesh";
    }
    if ("SkinnedMesh" in t && t.SkinnedMesh && t.SkinnedMesh!="" &&
        !reduxHasAsset(t.SkinnedMesh,".rhsm",cache)) return "missing skinned mesh";
    foreach (key in ["Ragdoll","Skeleton"])
        if (key in t && typeof t[key]=="string" && t[key]!="" &&
            !reduxHasAsset(t[key],".hkt",cache)) return "missing "+key;
    return null;
};

xr.reduxHasPreviewMesh <- function(t,cache=null)
{
    local kind=t.Type;
    return (kind==EObjectType.TYPE_DESTRUCTABLE || kind==EObjectType.TYPE_PLACEABLE ||
            kind==EObjectType.TYPE_ITEM || kind==EObjectType.TYPE_ANIMATED_SYSTEM) &&
        "Mesh" in t && typeof t.Mesh=="string" && t.Mesh!="data/items/editor/empty_mesh" &&
        (!("Model" in t) || !t.Model || t.Model=="") && reduxHasAsset(t.Mesh,".rhm",cache);
};

xr.reduxSpawn <- function(world,view,name)
{
    local t=reduxTemplate(name);
    if (!t) return reduxRefuse(redux.error,2);
    // Also cover direct commands, quick spawns and stale menu indexes.
    local error=reduxSpawnError(t,name);
    if (error) {
        if (!reduxHasPreviewMesh(t)) return reduxRefuse(error+" "+name,2);
        local mesh=t.Mesh;
        // Salvage just the static mesh. Do not initialize the missing
        // collision rig, attach children, or run the old object scripts.
        t=::q_Templates.CreateFlattenTemplate("item");
        t.Mesh <- mesh;
        t.Model <- null;
        t.Physic <- null;
        t.Pickable <- false;
        t.StaticAttachments <- null;
    }
    local tm=::q_Templates, kind=t.Type, npc=kind==EObjectType.TYPE_AGENT;
    local p=reduxPlace(view,t,npc);
    if (!p) {
        // A previous spawn often occludes the center ray. Search the nearby
        // horizontal arc for another clear space before refusing the action.
        local forward=::Vector(view.dir.X,view.dir.Y,0);
        if (forward.LengthSq()<0.0001) forward=::Vector(0,1,0);
        else forward.Normalize();
        local side=::Vector(forward.Y,-forward.X,0);
        foreach (step in [[1,0],[1,0.38],[1,-0.38],[1,0.82],[1,-0.82],[0.3,1],[0.3,-1]]) {
            local direction=forward*step[0]+side*step[1];
            direction.Normalize();
            p=reduxPlace({eye=view.eye,dir=direction},t,npc);
            if (p) break;
        }
        if (!p) return reduxRefuse(redux.error+" "+name,1);
        redux.error="";
    }
    local list=redux.objects, agents=0;
    for (local i=list.len()-1;i>=0;--i) {
        if (!reduxOwned(world,list[i])) list.remove(i);
        else if (list[i].npc) agents++;
    }
    if (list.len()>=160 || (npc && agents>=24)) return reduxRefuse("active object limit",3);
    local facing=::Vector(view.eye.X-p.X,view.eye.Y-p.Y,0);
    t.Position <- p;
    if (facing.LengthSq()>0.0001) {
        facing.Normalize();
        t.Orientation <- ::Quaternion.CreateLookAtQuaternion(facing);
    } else t.Orientation <- ::Quaternion();
    t.NotSaveable <- true;
    if (kind==EObjectType.TYPE_DESTRUCTABLE) t.PhysicsDeactivated <- false;
    local obj=tm.CreateFromTemplate(t);
    if (!obj || obj.IsDestroyed()) return reduxRefuse("creation failed "+name);
    redux.serial++;
    obj.SetPrivateValNotSaveable("dimobox_created",redux.serial);
    list.push({oid=obj.GetId(),token=redux.serial,npc=npc});
    return true;
};

xr.reduxRemove <- function(world,oid,all)
{
    local list=redux.objects;
    for (local i=list.len()-1;i>=0;--i) {
        local ref=list[i];
        if (oid!=null && ref.oid!=oid) continue;
        local obj=reduxOwned(world,ref);
        if (obj) obj.DestroySelf();
        list.remove(i);
        if (redux.held && redux.held.oid==ref.oid) redux.held=null;
        if (obj && !all) return true;
    }
    return all;
};

xr.reduxMove <- function(world,view,launch)
{
    local ref=redux.held;
    redux.held=null;
    if (!ref) return false;
    if (!reduxOwned(world,ref)) return reduxRefuse("held object no longer exists",4);
    local body=objectBody(world,ref);
    if (!body) return false;
    local p=::Vector(body.GetCenterOfMass());
    if (p.DistanceSq(view.eye)>144.0 || !objectVisible(view.eye,p,ref.oid)) return false;
    if (launch) objectVelocity(body,view.dir*21.0,21.0);
    else {
        local dest=view.eye+view.dir*ref.distance;
        if (!objectVisible(view.eye,dest,ref.oid)) return false;
        objectVelocity(body,(dest-p)*10.0,12.0);
        redux.held=ref;
    }
    return true;
};

// Redux hovercraft. Keep normal bindings and camera rotation, including
// mouse and HMD input. The hull is a pinned native mesh. Only the player
// capsule and the short forward and ground traces determine movement.
xr.reduxRestoreCamera <- function(v)
{
    local old=v.camera;
    v.camera=null;
    if (!old) return;
    local c=::CEntity.GetCamera();
    if (c.GetId()!=old.id || ::CEntity.GetParentEntityId(c)!=old.parentId) return;
    if (::Vector(c.GetPosition()).DistanceSq(old.last)>0.000004) return;
    c.SetPosition(old.base.X,old.base.Y,old.base.Z);
};

// Do not use QAgent.SetVisible here. It toggles the entire inventory,
// including unequipped weapons and child objects owned by the HUD.
xr.reduxDriverVisibility <- function(world,v,hide)
{
    local actor=world.GetPC();
    if (!actor || actor.GetId()!=v.driver ||
        actor.GetPrivateValNotSaveable("dimobox_driver")!=v.token) return;
    local body=actor.GetEntity();
    if (hide && !::CEntity.IsNull(body)) {
        v.body=body.GetId();
        body.SetVisible(false);
    } else if (v.body!=null && !::CEntity.IsNull(body) && body.GetId()==v.body) {
        body.SetVisible(true);
        v.body=null;
    }
    local gun=actor.GetWeapon();
    if (!gun || !gun.qm_Equipped) return;
    local entity=gun.GetEntity();
    if (::CEntity.IsNull(entity) || (eq.visual && eq.visual.hidden)) return;
    if (hide) {
        v.weapon=entity.GetId();
        entity.SetVisible(false);
    } else if (entity.GetId()==v.weapon) {
        entity.SetVisible(true);
        v.weapon=null;
    }
};

xr.reduxExit <- function(world)
{
    local v=redux.vehicle;
    if (!v) return false;
    redux.vehicle=null;
    try { reduxRestoreCamera(v); } catch (ignored) {}
    try { reduxDriverVisibility(world,v,false); } catch (ignored) {}
    local car=reduxOwned(world,v);
    if (car) car.DestroySelf();
    return true;
};

xr.reduxDriveView <- function(v,q,data)
{
    local c=::CEntity.GetCamera(), parentId=::CEntity.GetParentEntityId(c);
    local pos=::Vector(c.GetPosition()), old=v.camera;
    local base=pos;
    if (old && old.id==c.GetId() && old.parentId==parentId &&
        pos.DistanceSq(old.last)<0.000004) base=old.base;
    local rot=::Quaternion(c.GetWorldOrientation()).UnitInversed()*::Quaternion(c.GetOrientation());
    local origin=::Vector(c.GetWorldPosition())-rot.UnitInversed().MulByVector(pos-base);
    local shift=v.third ? q.MulByVector(::Vector(0,-8.3,0.74)) : v.face*1.35+::Vector(0,0,0.66);
    if (data && "lean" in data) shift+=q.MulByVector(data.lean);
    local dest=origin+shift;
    local hit=::QPhysic.Trace(origin.X,origin.Y,origin.Z,dest.X,dest.Y,dest.Z,
          EPhysicsLayer.EPL_LevelStatic | EPhysicsLayer.EPL_LevelStaticObstacles,false);
    if (hit.Hit) {
        local wall=::Vector(::CPhysicsContactInfo.HitPos(hit))-origin;
        local len=wall.Length();
        shift=len>0.18 ? wall*(1.0-0.18/len) : ::Vector(0,0,0);
    }
    local target=base+rot.MulByVector(shift);
    c.SetPosition(target.X,target.Y,target.Z);
    v.camera={id=c.GetId(),parentId=parentId,base=base,last=target};
};

// Redux hovercraft are authored nose-first along local -Y. Keep the
// controller, camera and collision traces in the player's +Y basis.
xr.reduxHullOrientation <- function(forward)
{
    return ::Quaternion.CreateLookAtQuaternion(forward*(-1.0));
};

xr.reduxDrive <- function(world,pc,data,now)
{
    local v=redux.vehicle;
    if (!v) return;
    if (!pc) {
        v.time=now;
        v.speed=::Vector();
        reduxRestoreCamera(v);
        reduxDriverVisibility(world,v,false);
        return;
    }
    local car=reduxOwned(world,v);
    if (!car || pc.id!=v.driver) { reduxExit(world); return; }
    local actor=world.GetPC();
    local q=::Quaternion(world.qm_CachedCameraOrientation);
    local forward=q.MulByVector(::Vector(0,1,0));
    forward.Z=0;
    if (forward.LengthSq()<0.0001) forward=v.face;
    else forward.Normalize();
    local lateral=::Vector(forward.Y,-forward.X,0);
    local gas=(::QInput.GetButtonState(EButton.MOVE_FORWARD) ? 1 : 0)-
              (::QInput.GetButtonState(EButton.MOVE_BACK) ? 1 : 0);
    local slide=(::QInput.GetButtonState(EButton.MOVE_RIGHT) ? 1 : 0)-
                (::QInput.GetButtonState(EButton.MOVE_LEFT) ? 1 : 0);
    local wish=forward*gas+lateral*slide;
    if (wish.LengthSq()>1.0) wish.Normalize();
    local dt=now-v.time;
    v.time=now;
    if (dt<0.0 || dt>0.2) {v.speed=::Vector();dt=0.0;}
    if (dt>0.05) dt=0.05;
    v.speed+=(wish*v.maxSpeed-v.speed)*(dt/(0.18+dt));
    v.face+=(forward-v.face)*(dt/(0.09+dt));
    if (v.face.LengthSq()<0.01 || v.face.Dot(forward) < -0.96) v.face=forward;
    else v.face.Normalize();
    local p=::Vector(actor.GetPosition());
    if (dt>0.0 && v.speed.LengthSq()>0.01) {
        // Integrate an extra hover boost on top of the native movement.
        // Check the full step including the hull's nose before moving.
        local step=v.speed*dt, dest=p+step;
        local probe=p+step*(1.0+1.6/step.Length());
        local mask=EPhysicsLayer.EPL_LevelStatic | EPhysicsLayer.EPL_LevelStaticObstacles |
             EPhysicsLayer.EPL_LevelBlockerPlayerAndCharacter | EPhysicsLayer.EPL_LevelBlockerPlayer;
        local wall=::QPhysic.Trace(p.X,p.Y,p.Z+0.8,probe.X,probe.Y,probe.Z+0.8,mask,false);
        local ground=::QPhysic.Trace(dest.X,dest.Y,dest.Z+0.45,dest.X,dest.Y,dest.Z-0.65,mask,false);
        if (!wall.Hit && ground.Hit) {
            local foot=::Vector(::CPhysicsContactInfo.HitPos(ground));
            if (foot.Z>dest.Z) dest.Z=foot.Z+0.02;
            actor.SetPosition(dest);
            p=dest;
        } else v.speed=::Vector();
    }
    car.SetPositionAndOrientation(p+::Vector(0,0,0.40),reduxHullOrientation(v.face));
    reduxDriveView(v,q,data);
    reduxDriverVisibility(world,v,true);
};

xr.reduxRide <- function(world,pc,action)
{
    local name=reduxCars[action-17];
    local tm=::q_Templates;
    if (!tm.HasTemplate(name) && !tm.GetTemplateFile(name)) return reduxRefuse("missing car "+name,2);
    local model=tm.CreateFlattenTemplate(name);
    if (!model || !reduxHasAsset(model.Mesh,".rhm",null) || !reduxHasAsset(model.Physic,".hkt",null))
        return reduxRefuse("invalid vehicle "+name,2);
    if (redux.vehicle) reduxExit(world);
    if (drift) leanCamera(world,null);
    redux.held=null;
    local p=::Vector(world.GetPC().GetPosition());
    local face=::Quaternion(world.qm_CachedCameraOrientation).MulByVector(::Vector(0,1,0));
    face.Z=0;
    if (face.LengthSq()<0.0001) face=::Vector(0,1,0);
    else face.Normalize();
    // Load the authored vehicle hull without traffic alarms, explosions,
    // or scripts tied to campaign objectives.
    local car=tm.CreateFromTemplate("placeable",{
        Position=p+::Vector(0,0,0.40),Orientation=reduxHullOrientation(face),
        Mesh=model.Mesh,Physic=model.Physic,Pin=true,Immortal=true,NotSaveable=true,
        CollisionGroup={colGroup=EPhysicsLayer.EPL_NoCollisions,colGroupLR=EPhysicsLayer.EPL_NoCollisions}
    });
    if (!car || car.IsDestroyed()) return reduxRefuse("could not create "+name);
    redux.serial++;
    car.SetPrivateValNotSaveable("dimobox_created",redux.serial);
    world.GetPC().SetPrivateValNotSaveable("dimobox_driver",redux.serial);
    redux.vehicle={oid=car.GetId(),token=redux.serial,driver=pc.id,third=true,camera=null,
       body=null,weapon=null,face=face,speed=::Vector(),
       maxSpeed=action==19 ? 13.0 : (action==18 ? 10.0 : 8.0),
       time=::QTimer.GetEngineTime()};
    return true;
};

xr.reduxTool <- function(world,pc,view,action)
{
    if (redux.vehicle && action!=10 && action!=13 && (action<17 || action>21))
        return reduxRefuse("leave the vehicle first",5);
    if (action==22) {
        local user=world.GetUser();
        redux.held=null;
        user.FlyMode(!user.qm_FreeCam);
        redux.fly=user.qm_FreeCam;
        return true;
    }
    if (action==23) return reduxTarget(world,redux.mask==null);
    if (action>=100) {
        if (!("reduxCatalog" in this) || catalogMap!=redux.map || action-100>=reduxCatalog.len())
            return reduxRefuse("catalog not ready",5);
        return reduxSpawn(world,view,reduxCatalog[action-100]);
    }
    if (action>=3 && action<=7) return reduxSpawn(world,view,reduxQuick[action-3]);
    if (action==8 && redux.held) {
        redux.held=null;
        return true;
    }
    if (action==8 || action==9) {
        local hit=meleeRay(view.eye,view.eye+view.dir*(action==8 ? 10.0 : 80.0));
        if (!hit || hit.oid<0 || hit.oid==pc.id) return reduxRefuse("no target",4);
        local owned=null;
        foreach (ref in redux.objects)
            if (ref.oid==hit.oid && reduxOwned(world,ref)) {owned=ref;break;}
        if (!owned) return reduxRefuse("target is not a spawned object",4);
        if (action==9) return reduxRemove(world,hit.oid,false);
        if (owned.npc) return reduxRefuse("cannot move an NPC with this tool",4);
        local e=::CPhysicsContactInfo.EntityHit(hit.trace);
        if (::CEntity.IsNull(e)) return false;
        local ref={oid=hit.oid,token=owned.token,id=e.GetId(),distance=3.0};
        if (!objectBody(world,ref)) return reduxRefuse("object has no movable rigid body",4);
        local mass=::CEntity.GetMass(ref.id,-1);
        if (mass<=0.0 || mass>250.0) return false;
        redux.held=ref;
        return reduxMove(world,view,false);
    }
    if (action==10 || action==13) {
        if (redux.vehicle && (action==10 || (redux.objects.len() &&
            redux.objects.top().oid==redux.vehicle.oid))) {
            reduxExit(world);
            if (action==13) return true;
        }
        return reduxRemove(world,null,action==10);
    }
    if (action==11) {
        local actor=world.GetPC();
        actor.SetImmortal(!actor.IsImmortal());
        return true;
    }
    if (action==12) return redux.held ? reduxMove(world,view,true) : reduxRefuse("no held object",4);
    if (action==14) {
        local s=world.GetPC().GetStats();
        s.SetCounter("HP",s.GetCounter("HP_max")-s.GetCounter("HPPickupsReserve"));
        foreach (k in ["SP","EP1","EP2"]) s.SetCounter(k,s.GetCounter(k+"_max"));
        return true;
    }
    if (action>=17 && action<=19) return reduxRide(world,pc,action);
    if (action==20 && redux.vehicle) {
        redux.vehicle.third=!redux.vehicle.third;
        return true;
    }
    if (action==21) return reduxExit(world);
    return false;
};

xr.reduxTick <- function(world,pc,data,now,inMenu)
{
    local r=redux;
    local fresh=data && "reduxId" in data && data.reduxId>0 && data.reduxId!=r.id;
    if (!r.map && !r.pending && !fresh) return;
    try {
        local area=world.GetArea();
        if (r.map && (!area || r.epoch!=generation ||
                      world.qm_AreaName.tolower()!=reduxMaps[r.map])) reduxReset();
        if (r.pending && area) {
            if (world.qm_AreaName.tolower()!=reduxMaps[r.pending]) reduxReset();
            else if (!reduxEnter(world) && pc) { reduxReset(); r.result=2; }
        } else if (r.pending && inMenu && now-r.requested>12.0) {
            reduxReset();
            r.result=2;
        }
        if (r.fly && !world.GetUser().qm_FreeCam) r.fly=false;
        if (r.map && pc && r.mask!=null && pc.id!=r.actorId) reduxTarget(world,true);
        if (r.vehicle) {
            try { reduxDrive(world,pc,data,now); }
            catch (e) { reduxExit(world); throw e; }
        }
        if (r.held) {
            if (!pc || !data) r.held=null;
            else reduxMove(world,reduxView(world,data),false);
        }
        if (!fresh) return;
        r.id=data.reduxId;
        r.result=2;
        r.error="";
        r.reason=0;
        local action=data.reduxAction;
        if (action in reduxMaps) {
            if (!inMenu || area || r.pending || ::QSaveGameSystem.IsOperating()) {
                reduxRefuse("cannot change map now");
                return;
            }
            r.pending=action;
            r.requested=now;
            ::LoadMap(reduxMaps[action]);
            r.result=1;
        } else if (r.map && (pc || (r.fly && action==22)) && world.GetUser().qm_SurvivalMode) {
            if (reduxTool(world,pc,reduxView(world,data),action)) r.result=1;
            else if (!r.error.len()) reduxRefuse("no valid target for tool "+action,4);
        } else reduxRefuse("sandbox not ready",5);
    } catch (e) {
        r.result=2;
        r.reason=6;
        r.held=null;
        r.error=e.tostring();
        ::print("Dimobox Redux sandbox: "+r.error+"\n");
    }
};
