function step(row, dt = 0.02, yaw = 90, pitch = 0)
{
    ::pose = row;
    ::clock += dt;
    ::q_World.qm_CachedCameraOrientation = ::Quaternion(yaw, pitch, 0);
    local old = ::events;
    ::events = [];
    foreach (fn in old) fn();
    assert(::events.len() == 1);
    assert(!::dimoboxXR.reportedError);
}
function checkAck(s)
{
    assert(::split(::ack," ").len()==45);
    return ::ack.slice(0,s.len()) == s;
}
assert(::events.len() == 2 && ::calls == 0 && checkAck("1 1"));
step("1 1 45 45 0 0 1 0");
assert(::calls == 0);
step("2 1 10.0 0.0 0 0 1 0");
step("3 1 100 30 1 0 1 0\r\n");
assert(::calls == 2);
assert(::orientation.MulByVector(::Vector(0,1,0)).X > 0.99);
assert(::actualPitch < -0.52 && ::actualPitch > -0.53);
assert(::direction.X > 0.99);
step("3 1 100 30 1 0 1 0", 0.3);
assert(::calls == 2 && checkAck("3 1"));
step("4 0 360 0 0 0 1 0", 0.27);
assert(::calls == 2 && checkAck("4 1"));
::paused = true;
step("5 1 360 0 0 0 1 0");
assert(checkAck("5 0"));
::paused = false;
::user.qm_InCutscene = true;
step("6 1 60 0 0 0 1 0");
::user.qm_InCutscene = false;
::behavior.locked = true;
step("7 1 60 0 0 0 1 0");
::behavior.locked = false;
::cameraParent = 19;
step("8 1 60 0 0 0 1 0");
assert(::calls == 2);
::cameraParent = 0;
assert(::dimoboxXR.player(::q_World)!=null);
::cameraParent = 18;
::behavior.yaw = -0.75;
step("9 1 180 0 0 0 1 0");
assert(::calls == 3 && checkAck("9 1"));
assert(::behavior.yaw > -0.751 && ::behavior.yaw < -0.749);
foreach (bad in ["", "4 1 2 3 4 5", "5 1 0.1.1 0 1 1 0 0", "6 1 0 91 0 0 0 0",
                 "x 1 0 0 0 0 0 0", "7 1 nan 0 0 0 1 0", "8 1 0 0 0 0 0 0;"])
    assert(::dimoboxXR.decode(bad) == null);
local sample = ::dimoboxXR.decode("42 1 -40 10 1 0 1 0 2 0 1 5 6 9 -0.02 0.3 -0.12 0 1 0 0 0 1 15 0.12 0.56 0.04 0 1 0 0 0 1 -0.1 0 0.1");
assert(sample != null && sample.hands[1].fist && sample.hands[0].trigger && sample.twoHand);
assert(sample.slot == 2 && sample.mainHand == 0 && sample.lean.X < 0 && sample.selectId == 5 && sample.swingId == 6);
assert(::dimoboxXR.decode("42 1 -40 10 1 0 1 0 2 0 1 5 6 9 -0.02 0.3 -0.12 0 1 0 0 0 1 15 0.12 0.56 0.04 0 1 0 0 0 1 4 0 0") == null);
local ext = "43 1 -40 10 1 0 1 0 2 0 1 5 6 9 -0.02 0.3 -0.12 0 1 0 0 0 1 15 0.12 0.56 0.04 0 1 0 0 0 1 0.21 0 0 ";
local full = ::dimoboxXR.decode(ext + "13 5 2");
local contacts = ::dimoboxXR.decode(ext + "13 5 2 1 43 2");
assert(::dimoboxXR.decode(ext + "13 5 2 1 43 2 1").gunOverlay);
assert(::dimoboxXR.decode(ext + "13 5 2 1 43 2 1 2").terminalButton==2);
local packet = ext + "13 5 2 1 43 2 1 2 ";
local action=::dimoboxXR.decode(packet+"0 0 1 17 1309");
assert(action.flat && action.reduxId==17 && action.reduxAction==1309);
assert(::dimoboxXR.decode(packet+"0 1 1 17 22 169 100 4").tool==1);
assert(::dimoboxXR.decode(packet+"0 2 1 17 23 169 100 5").tool==2);
assert(::dimoboxXR.decode(packet+"0 2 0 17 23 169 100 5")==null);
assert(::dimoboxXR.decode(packet+"1 2 1 17 23 169 100 5")==null);
local headset=::dimoboxXR.decode(packet+"0 0 0 17 1309 185 50");
assert(!headset.flat && headset.eyeCm==185 && headset.reticle==50 && headset.reduxAction==1309);
local laser=::dimoboxXR.decode(packet+"0 0 0 0 0 185 0 -0.02 0.46 0.10");
assert(laser && laser.reticle==0 && ::fabs(laser.laser.Y-0.46)<0.001);
assert(::dimoboxXR.decode(packet+"0 0 0 0 0 185 0 0 2.0 0")==null);
assert(::dimoboxXR.decode(packet+"0 0 0 0 0 185 0 2 45").upgrade==45);
assert(::dimoboxXR.decode(packet+"0 0 1 0 0 185 0 2 45")==null);
assert(::dimoboxXR.decode(packet+"0 0 0 0 0 185 0 2 46")==null);
foreach (bad in ["185","185 101","139 50","206 50","180 -1","180 50 0"])
    assert(::dimoboxXR.decode(packet+"0 0 0 17 1309 "+bad)==null);
assert(::dimoboxXR.decode(packet+"0 0 1 0 1")==null);
assert(::dimoboxXR.decode(packet+"0 0 1 1 8200")==null);
local mod = ::dimoboxXR.decode(packet + "13 7 1");
assert(mod && mod.hl2==13 && mod.hl2Buttons==7 && mod.flat && mod.terminalButton==2);
assert(!::dimoboxXR.decode(packet + "0 0 0").flat);
foreach (old in [sample,full,contacts,::dimoboxXR.decode(packet),::dimoboxXR.decode("42 1 0 0 0 0 1 0")])
    assert(!old.flat && old.hl2==0 && old.hl2Buttons==0);
assert(::dimoboxXR.decode(packet+"1 168 0").hl2Buttons==168);
assert(::dimoboxXR.decode(packet+"21 81 0").hl2Buttons==81);
assert(::dimoboxXR.decode(packet+"21 41 1").hl2Buttons==41);
assert(::dimoboxXR.decode(packet+"21 25 0")==null);
assert(::dimoboxXR.decode(packet+"21 97 1")==null);
foreach (bad in ["1","2 1","14 1 0","1 8 1","1 256 0","1 16 0","1 1 2","-1 0 0","3 0 00","3 2 0 0"])
    assert(::dimoboxXR.decode(packet + bad)==null);
assert(::dimoboxXR.decode(ext + "13 5 2 1 43 2 1 4")==null);
assert(::dimoboxXR.decode(ext + "13 5 2 1 43 2 1 00")==null);
assert(::dimoboxXR.decode(ext + "13 5 2 1 43 2 3")==null);
assert(contacts.overlay && contacts.punchL==43 && contacts.punchR==2);
assert(::dimoboxXR.decode(ext + "13 5 2 4 43 2")==null);
assert(full.modeId == 13 && full.modeChoice == 5 && full.modeSlot == 2);
foreach (invalid in ["13 6 2", "13 1 3", "13 1", "13 1 2 4", "-1 2 1"])
    assert(::dimoboxXR.decode(ext + invalid) == null);
local previous = ::CEntity;
local cam = {
    pos = ::Vector(0,0,1.7), GetId=function(){ return 12; },
    GetPosition=function(){ return pos; }, GetWorldPosition=function(){ return pos; },
    GetOrientation=function(){ return ::Quaternion(); }, GetWorldOrientation=function(){ return ::Quaternion(); },
    SetPosition=function(x,y,z){ pos=::Vector(x,y,z); }
};
::CEntity = { GetCamera=function() : (cam){ return cam; }, GetParentEntityId=function(c){ return 18; } };
::EPhysicsLayer <- { EPL_LevelStatic=8, EPL_LevelStaticObstacles=65536 };
::QPhysic <- { wall=false, Trace=function(x,y,z,tx,ty,tz,mask,flag){
    assert(mask == 65544 && ::fabs(x)<0.001 && ::fabs(tx-0.27)<0.001);
    return { Hit=wall };
}};
::q_World.qm_CachedCameraOrientation=::Quaternion();
::dimoboxXR.leanCamera(::q_World,full);
::dimoboxXR.leanCamera(::q_World,full);
assert(::fabs(cam.pos.X-0.21)<0.001);
::QPhysic.wall=true;
::dimoboxXR.leanCamera(::q_World,full);
assert(::fabs(cam.pos.X)<0.001);
::QPhysic.wall=false;
::dimoboxXR.leanCamera(::q_World,full);
::dimoboxXR.release(::q_World);
assert(::fabs(cam.pos.X)<0.001 && ::dimoboxXR.drift==null);
::QPhysic.Trace=function(x,y,z,tx,ty,tz,mask,flag) {
    assert(::fabs(z-1.7)<0.001 && tz>1.89 && tz<1.93);
    return {Hit=wall};
};
headset.lean=::Vector(0,0,0);
for(local i=0;i<60;++i) ::dimoboxXR.leanCamera(::q_World,headset);
assert(::fabs(cam.pos.Z-1.86)<0.001 && ::fabs(cam.pos.Y-0.135)<0.001);
::QPhysic.wall=true;
::dimoboxXR.leanCamera(::q_World,headset);
assert(::fabs(cam.pos.Z-1.7)<0.001);
::QPhysic.wall=false;
::dimoboxXR.leanCamera(::q_World,headset);
headset.flat=true;
::dimoboxXR.leanCamera(::q_World,headset);
assert(::fabs(cam.pos.Z-1.7)<0.001 && ::dimoboxXR.drift==null);
local saved=::dimoboxXR.sample;
local hud={qm_CrosshairActive="",qm_AnimatixCrosshair=true,scale=1.0,
    FindCrosshairItem=function(name){assert(name=="Root");return this;},
    SetScale=function(value){scale=value;}};
::QAreaLoader <- {GetFOVmult=function(){return 1.0;}};
::dimoboxXR.sample=headset;
::dimoboxXR.scaleReticle(hud);
assert(hud.scale==1.0);
headset.flat=false;
::dimoboxXR.scaleReticle(hud);
assert(hud.scale==0.5);
hud.qm_CrosshairActive="use";hud.scale=1.0;
::dimoboxXR.scaleReticle(hud);
assert(hud.scale==1.0);
::dimoboxXR.sample=laser;
hud.qm_CrosshairActive="";
::dimoboxXR.scaleReticle(hud);
assert(hud.scale==0.0);
::dimoboxXR.sample=saved;
delete ::QAreaLoader;
::CEntity=previous;
delete ::QPhysic;
delete ::EPhysicsLayer;
::dimoboxXR.resumeLevel();
step("89 0 0 0 0 0 1 0");
assert(::events.len()==1 && ::dimoboxXR.seq==89);
// Real ticks, including transitions across the stock, PC and tracked modes.
// The extended row contains live lean, aim, fists and wheel signals. None
// of those may reach Redux on the flat path.
local vr=::dimoboxXR, before=::calls;
local row=packet.slice(2);
step("90"+row+"0 0 1");
assert(vr.flatMode && ::calls==before && !vr.poseError && !vr.objectError);
local oldGame=vr.hl2Game, oldGear=vr.equipment, oldObjects=vr.objects;
local log={game=0,gear=0,objects=0,lastSlot=-1};
vr.hl2Game=function(w,p,d,t) : (log){
    log.game++;
    hl2.index=d.hl2;
    hl2.reserve=34;
    hl2.reload=499;
    return true;
};
vr.equipment=function(w,p,d,t) : (log){log.gear++;};
vr.objects=function(w,p,d,t) : (log){log.objects++;if (d) log.lastSlot=d.slot;};
step("91"+row+"0 0 1");
assert(log.game==0 && log.gear==0 && log.objects==0);
step("92"+row+"5 4 1",0.02,-23.75,19.5);
assert(log.game==1 && log.gear==0 && log.objects==0 && ::calls==before);
local ackRow=::split(::ack," ");
assert(ackRow.len()==45 && ackRow[25]=="0" && ackRow[26]=="5" && ackRow[27]=="34");
assert(ackRow[28]=="499" && ackRow[29]=="0" && ackRow[30]=="0" && ackRow[31]=="0");
assert(ackRow[32]=="-2375" && ackRow[33]=="-1950");
step("93"+row+"0 0 1");
assert(vr.hl2.index==0 && vr.hl2.reload==-1 && !vr.hl2.reserve && log.gear==0);
local area=::area;
::area=null;
::q_menuManager <- {top="main",IsInMainMenu=function(){return true;},Top=function(){return top;}};
step("94"+row+"0 0 1");
assert(::split(::ack," ")[25]=="1");
::q_menuManager.top="options";
step("95"+row+"0 0 1");
assert(::split(::ack," ")[25]=="0");
::q_menuManager.top="main";
::q_World.qm_LoadWorldInProgress <- true;
step("96"+row+"0 0 1");
assert(::split(::ack," ")[25]=="0" && log.gear==0 && log.objects==0);
delete ::q_World.qm_LoadWorldInProgress;
delete ::q_menuManager;
::area=area;
local tracked=" 1 0 0 0 0 1 0 3 0 0 5 6 9 -0.02 0.3 -0.12 0 1 0 0 0 1 15 0.12 0.56 0.04 0 1 0 0 0 1 0 0 0 13 5 2 1 43 2 1 0 ";
step("97"+tracked+"9 1 0");
assert(log.game==2 && !log.gear && log.objects==1 && log.lastSlot==1 && ::calls==before+1);
step("98"+tracked+"0 0 0");
assert(log.game==2 && log.gear==1 && log.objects==2 && log.lastSlot==3 && !vr.hl2.index);
::user.qm_HardLandingInProgress=true;
::behavior.locked=true;
step("99"+tracked+"0 0 0");
assert(checkAck("99 1") && ::calls==before+2);
::user.qm_HardLandingInProgress=false;
::behavior.locked=false;
::user.qm_Dying=true;
vr.ack(::clock,false,false,0,0);
assert(::ack.slice(-2)==" D");
::user.qm_Dying=false;
::user.qm_DeathState=true;
vr.ack(::clock,false,false,0,0);
assert(::ack.slice(-2)==" D");
::user.qm_DeathState=false;
vr.ack(::clock,true,false,0,0);
assert(::ack.find(" D")==null);
vr.hl2Game=oldGame;
vr.equipment=oldGear;
vr.objects=oldObjects;
// Validate a tracked ballistic pointer against ground, route, headroom and
// player-only blockers, then move exactly once on an approved release.
local prefix=packet+"0 0 0 0 0 185 0 3 12 ";
local tp=vr.decode(prefix+"0 0 0.3 -0.3 0 1 0");
assert(tp && tp.blink.id==12 && !tp.blink.drop);
assert(!vr.decode(prefix+"0 0 0 0 0 0 0"));
assert(!vr.decode(prefix+"2 0 0 0 0 1 0"));

::EPhysicsLayer <- {All_LevelGeometryAndCreatures=1,EPL_LevelStatic=2,EPL_LevelStaticObstacles=4,
    EPL_LevelBlockerPlayerAndCharacter=8,EPL_LevelBlockerPlayer=16,EPL_Character=1024};
::CPhysicsContactInfo <- {HitPos=function(h){return h.point;},
    OIDHit=function(h){return "oid" in h ? h.oid : -1;}};
::QPhysic <- {
    obstruction="",Trace=function(x,y,z,a,b,c,mask,flag){
        if(mask!=6)assert((mask&24)==24);
        if(obstruction=="self" && (mask&1024) && y<0.51 && z>0)
            return {Hit=true,point=::Vector(x,y,z),oid=4};
        if((obstruction=="wall" && y<1.6 && b>=1.6 && z<1.0) ||
            (obstruction=="narrow" && x>0.42 && y<1.6 && b>=1.6) ||
            (obstruction=="ceiling" && z<1.7 && c>=1.7) ||
            (obstruction=="enemy" && (mask&1024) && y<2.1 && b>=2.1))
            return {Hit=true,point=::Vector(x,y,z)};
        if(z>=0 && c<=0 && z>c && !(obstruction=="gap" && y>1.0 && y<1.8)){
            local t=z/(z-c);
            return {Hit=true,point=::Vector(x+t*(a-x),y+t*(b-y),0)};
        }
        return {Hit=false};
    },
    GetSafePosition=function(x,y,z,r){assert(r==0.5);return ::Vector(x,y,obstruction=="centre"?1.0:0.0);},
    GetSafePositionFailed=function(p){return obstruction=="blocked";}
};
local sim={moves=0,GetPosition=function(){return ::Vector();},
    SetPosition=function(p){assert(p.Y>3 && p.Y<5);moves++;}};
local room={qm_CachedCameraPos=::Vector(0,0,1.8),qm_CachedCameraOrientation=::Quaternion(),
    GetArea=function(){return ::area;}, GetPC=function() : (sim){return sim;}};
local player={id=4};
local t=6.0;
foreach(reason in ["wall","narrow","ceiling","gap","enemy","blocked"]){
    ::QPhysic.obstruction=reason;
    vr.blinkStep(room,player,tp,t);
    assert(vr.blink.state!=1);
    t+=0.1;
}
foreach(reason in ["self","centre"]){
    ::QPhysic.obstruction=reason;
    vr.blinkStep(room,player,tp,t);
    assert(vr.blink.state==1 && vr.blink.reason==0);t+=0.1;
}
::QPhysic.obstruction="";
vr.blinkStep(room,player,tp,t);
assert(vr.blink.state==1 && vr.blinkPacket(room).find(" T 12 1 ")==0);
tp.blink.drop=true;
::QPhysic.obstruction="wall";
vr.blinkStep(room,player,tp,t+0.02);
assert(!sim.moves);
::QPhysic.obstruction="";
tp.blink.drop=false;
vr.blinkStep(room,player,tp,t+0.2);
tp.blink.drop=true;
vr.blinkStep(room,player,tp,t+0.22);
vr.blinkStep(room,player,tp,t+0.23);
assert(sim.moves==1);
delete ::QPhysic;delete ::CPhysicsContactInfo;delete ::EPhysicsLayer;
::print("XR teleport approved release, capsule, gap, blockers, enemy, clearance and repeat checks passed\n");
vr.resumeLevel();
::print("Squirrel XR script, VR weapon HUD, laser pose, height, input and release passed\n");
