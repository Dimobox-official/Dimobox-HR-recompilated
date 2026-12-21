
// Exercise Redux against a fake game using the Sandbox API only.
{
 local bridge=::dimoboxXR;
 local box=bridge.redux;
 local loaded={value=null};
 ::QSaveGameSystem <- {busy=false,IsOperating=function(){ return busy; }};
 ::LoadMap <- function(name) : (loaded) { loaded.value=name; };
 ::EObjectType <- { TYPE_AGENT=1,TYPE_DESTRUCTABLE=2,TYPE_ITEM=3,TYPE_ENTITY=4,
   TYPE_LIGHT=5,TYPE_DUMMY=6,TYPE_WEAPON=7,TYPE_FLARE=8,TYPE_EMITTER=9,TYPE_PLACEABLE=10,TYPE_ACTIONPOINT=11,TYPE_REMAINS=12,TYPE_ANIMATED_SYSTEM=13,TYPE_SCRIPT_OBJECT=14,TYPE_PROJECTILE=15 };
 local controller={ qm_Template={},qm_ScriptActivate=function(){assert(false);},
   qm_ScriptUpdate=function(){assert(false);},GetObjectByName=function(n){return null;}};
 local a={ marker=0,body={visible=true,GetId=function(){return 80;},SetVisible=function(v){visible=v;}},
             gun={qm_Equipped=true,visible=true,GetId=function(){return 81;},GetEntity=function(){return this;},
                  SetVisible=function(v){visible=v;}},
             GetId=function(){return 4;},GetEntity=function(){return body;},GetWeapon=function(){return gun;},
             SetPrivateValNotSaveable=function(k,v){marker=v;},GetPrivateValNotSaveable=function(k){return marker;},
             p=::Vector(0,0,0),GetPosition=function(){return p;},SetPosition=function(next){p=::Vector(next);}, Immortal=false,GetStats=function(){return this;},
    IsImmortal=function(){return Immortal;},SetImmortal=function(s){Immortal=s;},
    HP=5,HP_max=110,HPPickupsReserve=10,SP=0,SP_max=70,EP1=0,EP2=0,EP1_max=70,EP2_max=99,
    GetCounter=function(key){return this[key];},SetCounter=function(key,v){this[key]=v;}};
 local w={area=null,objs={},qm_AreaName="",qm_CachedCameraPos=::Vector(0,0,1.8),
   qm_CachedCameraOrientation=::Quaternion(),user={qm_SurvivalMode=controller},
   GetArea=function(){return area;},GetUser=function(){return user;},GetPC=function() : (a) {return a;},
   GetById=function(id){return id in objs ? objs[id] : null;}};
 local pl={id=4};
 local dat={reduxId=1,reduxAction=1,flat=true};
 ::EPhysicsLayer <- {All_LevelGeometryAndCreatures=1,EPL_NoCollisions=64,EPL_LevelBlockerPlayerAndCharacter=8,EPL_LevelBlockerPlayer=16,EPL_LevelStatic=2,EPL_LevelStaticObstacles=4,All_Visibility=9};
 ::QPhysic <- {
    oid=-1, p=::Vector(0,3.8,1.5),
    Trace=function(x,y,z,xx,yy,zz,mask,flag){
      if(mask==30) return {Hit=zz<z,point=::Vector(xx,yy,0)};if(mask==6) return {Hit=true,oid=-1,point=::Vector(x,y,0)};
      return {Hit=oid!=-1 && mask!=9,oid=oid,point=p};
    },
    GetSafePosition=function(x,y,z,r){return ::Vector(x,y,z);}, GetSafePositionFailed=function(p){return false;}
 };
 local body={GetId=function(){return 54;},GetCenterOfMass=function(){return ::Vector(0,2.1,1.5);},GetAgent=function(){return ::QPhysic.oid;},v=null};
 ::CEntity <- {
    GetById=function(id) : (body) { return id==54 ? body : null; },IsNull=function(v){return v==null;},
    GetIsPinned=function(e){return false;}, GetParentEntityId=function(e){return 0;},
    GetMass=function(id,bone){return 6.0;},SetVelocity=function(e,x,y,z){e.v=::Vector(x,y,z);}
 };
 ::CPhysicsContactInfo <- {
    OIDHit=function(h){return h.oid;},HitPos=function(h){return h.point;},EntityHit=function(h) : (body) {return body;}
 };
 ::QEntityLoader <- { ENTITY_TYPE_SKINNED_MESH=3 };
 ::QFileSystem.Exist <- function(path) {
   return path=="mesh.rhm" || path=="physic.hkt" || path=="actor.rhsm" || path=="actor.hkt";
 };
 ::q_Templates <- {
   id=200,HasTemplate=function(n){return n!="missing";},GetTemplateFile=function(n){return null;},
   CreateFlattenTemplate=function(n) {
     if (n=="zombie_redux") return {Type=1,Model="m_zombie_redux",AIDefaults={StandByAnimations=["idle"]}};
     if (n=="zombie_spitter_2") return {Type=1,Model="m_zombie_fast",Stats={HP=100},
       Speed=1.2,AIDefaults={HasSpit=true},Equipment={W1={item="w_zombie"}}};
     if (n=="zombie_suicider_1") return {Type=1,Model="m_zombie_slow",Stats={HP=75},
       Speed=null,AIDefaults={HasSuicide=true},Equipment=null,Objects=["test_barrel"],
       Private={SuicideRange=6},Events={},CrawlingAI={}};
     if (n=="m_empty") return {Type=4,EntityType=3,Model=null,Mesh=""};
     if (n=="chest01") return {Type=13,Mesh="chest",Physic="chest",Model=null,Skeleton="chest_skeleton",BlendTreeDefinition={}};
     if (n=="m_native" || n=="m_broken" || n=="m_zombie_redux") return {Type=4,EntityType=3,Model=null,
       Mesh=n!="m_broken" ? ["actor"] : ["actor","missing"],Skeleton="actor",Ragdoll="actor"};
     if (n=="dlc_trooper_melee") return {Type=1,IsPlayer=false,Model="m_broken"};
     local npc=n=="gorilla_melee_test" || n.find("dlc_")==0 || n=="construction_ranged" || n=="gorilla_grenadier_jet_1";
     local ty=npc ? 1 : 2;
     return {Type=ty,Physic="physic",Model=npc ? "m_native" : null,Mesh="mesh",IsPlayer=false,IsFlyer=n.find("bird")!=null,Radius=0.4,
             DieIfNoNavMesh=true};
   },
   CreateFromTemplate=function(t,opts=null) : (w) {
     if(opts) {assert(t=="placeable" && opts.Immortal && opts.Pin);t=opts;}
     assert(t.NotSaveable);
     local obj={id=++id,t=t,mark=null,dead=false,SetPositionAndOrientation=function(p,q){t.Position=p;t.Orientation=q;},
       DestroySelf=function(){dead=true;},IsDestroyed=function(){return dead;},
       IsPC=function(){return false;},GetId=function(){return id;},
       SetPrivateValNotSaveable=function(k,v){mark=v;},GetPrivateValNotSaveable=function(k){return mark;},
       IsOfType=function(ty){return t.Type==ty;},
       qm_PhysicsSystem=true,qm_SubEntityList={[54]=true}
     };
     w.objs[obj.id]<-obj;
     return obj;
   }
 };
 bridge.reduxTick(w,null,dat,1.0,true);
 assert(box.pending==1 && box.map==0 && loaded.value=="dlc0_pad_surv");
 w.area={}; w.qm_AreaName=loaded.value;
 bridge.generation++;
 bridge.reduxTick(w,null,null,2.0,false);
 assert(box.map==1 && box.pending==0 && controller.qm_ScriptActivate==null && box.error=="");
 controller.qm_ScriptUpdate();
 local run=function(code,expected=1) : (dat,bridge,pl,w,box) {
   dat.reduxId++;
   dat.reduxAction=code;
   bridge.reduxTick(w,pl,dat,3.0,false);
   if(box.result!=expected) ::print("redux code "+code+" error "+box.error+"\n");
   assert(box.result==expected);
 };
 w.user.qm_FreeCam <- false;
 w.user.FlyMode <- function(mode){qm_FreeCam=mode;};
 w.user.PCFireStop <- function(id){};
 w.user.blocked <- false;
 w.user.SetFireDisablingFlag <- function(on,flag){blocked=on;};
 a.GetAI <- function(){return this;};
 a.GetReputation <- function(){return this;};
 a.qm_Affiliation <- 5;
 a.SetVisibilityMasks <- function(owner){assert(this==owner);};
 run(22);assert(box.fly && w.user.qm_FreeCam);
 dat.reduxId++;bridge.reduxTick(w,null,dat,3.0,false);
 assert(!box.fly && !w.user.qm_FreeCam);
 run(23);assert(a.qm_Affiliation==0);
 run(23);assert(a.qm_Affiliation==5);
 local low=bridge.reduxPlace({eye=::Vector(0,0,1.6),dir=::Vector(0,0.12,-0.99)},
                            {Radius=0.4,IsFlyer=true},true);
 assert(low && low.Y>5.0 && low.Z>1.5);
 run(3); run(4); run(5); run(6); run(7);
 assert(box.objects.len()==5);
 bridge.reduxTick(w,pl,dat,3.1,false);
 assert(box.objects.len()==5);
 run(1,2);
 run(11);assert(a.Immortal);run(11);assert(!a.Immortal);
 run(14);assert(a.HP==100 && a.SP==70 && a.EP1==70 && a.EP2==99);
 ::QPhysic.oid=201;
 local tool={flat=true,tool=1,hl2Buttons=0};
 bridge.reduxFlatTool(w,pl,tool);assert(!a.gun.visible && w.user.blocked);
 tool.hl2Buttons=1;bridge.reduxFlatTool(w,pl,tool);assert(box.held);
 tool.hl2Buttons=0;bridge.reduxFlatTool(w,pl,tool);assert(!box.held);
 bridge.hl2Stop(w);assert(a.gun.visible && !w.user.blocked);
 run(8);assert(box.held && body.v!=null);run(8);assert(!box.held);
 run(8);run(12);assert(!box.held && body.v.Y>20);
 run(9);assert(box.objects.len()==4 && w.objs[201].dead);
 run(9,2);
 assert(box.reason==4);
 ::QPhysic.oid=-1;
 run(13);assert(box.objects.len()==3 && w.objs[205].dead);
 w.objs[202].mark=-1; // reused ID
 run(10);assert(box.objects.len()==0 && !w.objs[202].dead && w.objs[203].dead && w.objs[204].dead);
 local oldWriter=::QFileWriter;
 local written={text=""};
 ::QFileWriter=function(path) : (written) {
   assert(path=="dimobox_catalog.txt");
   return {IsInvalid=function(){return false;},Save=function(content) : (written) {written.text=content;}};
 };
 ::q_Templates.qm_LazyScriptsLoading <- false;
 ::q_Templates.qm_mapFiles <- {chest01="scripts/collectable/chest01.nut",barrel="scripts/placeables/barrel.nut"};
 ::q_Templates.qm_mapLevelFiles <- {dlc_bird_saw_1="scripts/creature/dlc_bird_saw_1.nut",
     chick_test_01_a="scripts/placeables/chick_test_01_a.nut",gorilla_melee_test="scripts/creature/gorilla_melee_test.nut"};
 bridge.catalogRefresh(w,3.0);
 ::QFileWriter=oldWriter;
 assert(written.text=="1 5\nProps\tbarrel\nUnavailable\tchest01\nCut\tchick_test_01_a\nEnemies\tdlc_bird_saw_1\nCut\tgorilla_melee_test\nend\n");
 assert(bridge.reduxCatalog[1]=="chest01" && bridge.reduxGroups[3]=="Enemies");
 assert(bridge.reduxSpawnError({Type=1,Model="m_broken"},"gorilla_melee_test")=="missing mesh");
 assert(bridge.reduxSpawnError({Type=1,Model="m_empty"},"gorilla_melee_test")=="missing mesh");
 assert(bridge.reduxSpawnError({Type=1,Model=null},"gorilla_melee_test")=="invalid model");
 assert(bridge.reduxSpawnError({Type=1,Model="m_native"},"chick_test_01_a")=="unverified arena AI");
 local spit=bridge.reduxTemplate("zombie_spitter_2");
 assert(spit.Model=="m_zombie_redux" && spit.Stats.HP==100 && spit.Speed>1.1);
 assert(spit.Equipment.W1.item=="w_zombie" && spit.AIDefaults.HasSpit);
 assert(spit.AIDefaults.StandByAnimations[0]=="idle");
 assert(!bridge.reduxSpawnError(spit,"zombie_spitter_2"));
 local bomb=bridge.reduxTemplate("zombie_suicider_1");
 assert(bomb.AIDefaults.HasSuicide && bomb.Objects[0]=="test_barrel" && bomb.Private.SuicideRange==6);
 assert(!("HasSpit" in bomb.AIDefaults) && !("HasSuicide" in spit.AIDefaults));
 assert(bridge.reduxSpawnError(bomb,"zombie_suicider")=="unverified arena AI");
 bridge.reduxCatalog <- ["m_native","missing"];
 run(100);run(101,2);run(102,2);
 assert(box.objects.len()==1 && w.objs[206].t.Model=="m_native");
 bridge.reduxCatalog.resize(664,"missing");
 bridge.reduxCatalog[267]="chest01";
 bridge.reduxCatalog[268]="dlc_trooper_melee";
 bridge.reduxCatalog[302]="construction_ranged";
 bridge.reduxCatalog[663]="gorilla_grenadier_jet_1";
 run(367,2);assert(box.error=="missing physics chest01");
 run(368,2);assert(box.error=="missing mesh dlc_trooper_melee");
 run(402,2);assert(box.error=="unverified arena AI construction_ranged");
 run(763,2);assert(box.error=="unverified arena AI gorilla_grenadier_jet_1");
 assert(box.reason==2);
 assert(::q_Templates.id==206 && box.objects.len()==1);
 assert(bridge.reduxSpawnError({Type=2,Mesh="mesh",MeshPhysic=true},"test")=="missing collision mesh");
 assert(bridge.reduxSpawnError({Type=2,Mesh="mesh",Physic="physic",Skeleton="absent"},"test")=="missing Skeleton");
 assert(bridge.reduxSpawnError({Type=2,Mesh={EntityType=3,Mesh="actor",Skeleton="actor"}},"test")==null);
 local camera={p=::Vector(0,0,0),
   GetId=function(){return 96;},
   GetPosition=function(){return p;},GetWorldPosition=function(){return p+::Vector(0,0,1.8);},
   GetOrientation=function(){return ::Quaternion();},GetWorldOrientation=function(){return ::Quaternion();},
   SetPosition=function(x,y,z){p=::Vector(x,y,z);}
 };
 ::CEntity.GetCamera <- function() : (camera) {return camera;};
 ::EButton <- {MOVE_FORWARD=4,MOVE_BACK=5,MOVE_LEFT=2,MOVE_RIGHT=3};
 ::QInput <- {key=4,GetButtonState=function(b){return b==key;}};
 local savedtrace=::QPhysic.Trace;
 ::QPhysic.Trace=function(x,y,z,xx,yy,zz,mask,flag){
    if(mask==30) return {Hit=zz<z,point=::Vector(xx,yy,0)};
    return {Hit=false};
 };
 run(17);
 assert(box.vehicle && box.vehicle.third);
 assert(::direction.Y < -0.99);
 local carid=box.vehicle.oid;
 local advancing=function() : (bridge,w,pl,dat,box) {
    local t=box.vehicle.time;
    for(local i=1;i<=35;++i) {
       bridge.reduxTick(w,pl,dat,t+0.02*i,false);
       if (!box.vehicle) ::print("drive error "+box.error+"\\n");
       assert(box.vehicle);
    }
 };
 advancing();
 assert(a.p.Y>3 && camera.p.Y < -8 && camera.p.Y > -9 && !a.body.visible && !a.gun.visible);
 assert(w.objs[carid].t.Position.Y==a.p.Y);
 assert(::direction.Y < -0.99);
 run(20);
 assert(box.vehicle && !box.vehicle.third);
 advancing();
 assert(camera.p.Y>0 && camera.p.Y<2);
 bridge.reduxTick(w,null,null,6.0,false);
 assert(camera.p.LengthSq()==0.0 && a.body.visible && a.gun.visible);
 advancing();
 assert(camera.p.Y>0 && camera.p.Y<2);
 run(21);
 assert(!box.vehicle && w.objs[carid].dead && camera.p.LengthSq()==0.0 && a.body.visible && a.gun.visible);
 run(18);carid=box.vehicle.oid;
 ::QInput.key=3;advancing();
 assert(a.p.X>4.0);
 run(19);assert(w.objs[carid].dead);
 carid=box.vehicle.oid;advancing();
 run(10);assert(w.objs[carid].dead && !box.vehicle && camera.p.LengthSq()==0.0 && a.body.visible && a.gun.visible);
 run(21,2);
 ::QPhysic.Trace=savedtrace;
 ::print("Hovercraft spawn, movement, cleanup and camera passed\n");
 bridge.generation++;
 run(3,2);
 assert(box.map==0 && box.objects.len()==0);
 w.area=null;
 foreach (n in [2,15,16]) {
   dat.reduxId++;dat.reduxAction=n;
   bridge.reduxTick(w,null,dat,4.0,true);
   assert(box.pending==n && box.map==0);
   w.area={};w.qm_AreaName=loaded.value;
   bridge.generation++;
   bridge.reduxTick(w,pl,null,5.0,false);
   assert(box.map==n && box.pending==0);
   run(6);
   local npc=w.objs[box.objects[0].oid];
   assert(npc.t.DieIfNoNavMesh==(n<15));
   assert((bridge.reduxSpawnError(npc.t,"dlc_gorilla_grenadier")!=null)==(n>=15));
   assert(bridge.reduxSpawnError(npc.t,"gorilla_grenadier")==null);
   w.area=null;
   bridge.reduxTick(w,null,dat,8.0,true);
   assert(!box.map && !box.pending && box.objects.len()==0);
 }
 ::print("Redux sandbox: four routes, no waves, 5 quick spawns, tools, ownership, replay and catalog passed\n");
}
