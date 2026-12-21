// The PC collision profile uses the HR player capsule (height 2, radius .5).
// Only validate a direct walkable corridor. Never accept a destination
// from the controller file: it supplies an aim pose and a gesture ID.
xr.blink <- { id=0, state=0, reason=0, pos=null, from=null, last=-1.0, cooldown=-1.0, area=null, actor=-1 };
xr.blinkTrace <- function(a,b,mask) {
    local hit=::QPhysic.Trace(a.X,a.Y,a.Z,b.X,b.Y,b.Z,mask,false);
    if(!hit.Hit)return null;
    // The full actor mask can report the player's own capsule. Cast back
    // from the far side to keep any other actor between the endpoints.
    if((mask & EPhysicsLayer.EPL_Character) && blink.actor>=0 &&
       ::CPhysicsContactInfo.OIDHit(hit)==blink.actor){
        local other=::QPhysic.Trace(b.X,b.Y,b.Z,a.X,a.Y,a.Z,mask,false);
        if(other.Hit && ::CPhysicsContactInfo.OIDHit(other)!=blink.actor)
            return ::Vector(::CPhysicsContactInfo.HitPos(other));
        local solid=EPhysicsLayer.EPL_LevelStatic | EPhysicsLayer.EPL_LevelStaticObstacles |
            EPhysicsLayer.EPL_LevelBlockerPlayerAndCharacter | EPhysicsLayer.EPL_LevelBlockerPlayer;
        hit=::QPhysic.Trace(a.X,a.Y,a.Z,b.X,b.Y,b.Z,solid,false);
    }
    return hit.Hit ? ::Vector(::CPhysicsContactInfo.HitPos(hit)) : null;
};
xr.blinkFloor <- function(p,up,down) {
    return blinkTrace(p+::Vector(0,0,up),p-::Vector(0,0,down),
        EPhysicsLayer.EPL_LevelStatic | EPhysicsLayer.EPL_LevelStaticObstacles);
};
xr.blinkClear <- function(feet,goal,mask) {
    local delta=goal-feet;
    local horizontal=::Vector(delta.X,delta.Y,0), length=horizontal.Length();
    blink.reason=2;
    if(length<0.7 || length>6.0 || ::fabs(delta.Z)>0.55) return false;
    local side=::Vector(-delta.Y,delta.X,0)*(0.51/length);
    // Test the whole swept path including the player-only blocker layers.
    blink.reason=3;
    foreach(width in [-1.0,-0.5,0.0,0.5,1.0]) {
        foreach(z in [0.19,0.53,1.0,1.52,1.95]) {
            local off=side*width+::Vector(0,0,z);
            if(blinkTrace(feet+off,goal+off,mask)) return false;
        }
    }
    local count=1+(length/0.24).tointeger();
    for(local i=0;i<=count;i++) {
        local p=feet+delta*(i.tofloat()/count);
        blink.reason=4;
        local floor=blinkFloor(p,0.24,0.27);
        if(!floor || ::fabs(floor.Z-p.Z)>0.18) return false;
        blink.reason=5;
        if(blinkTrace(floor+::Vector(0,0,0.08),floor+::Vector(0,0,2.02),mask))return false;
    }
    for(local i=0;i<12;i++){
        local a=i*0.5235987756;
        local rim=::Vector(::cos(a)*0.51,::sin(a)*0.51,0);
        blink.reason=6;
        local foot=blinkFloor(goal+rim,0.22,0.24);
        if(!foot || ::fabs(foot.Z-goal.Z)>0.18) return false;
        blink.reason=7;
        foreach(z in [0.24,1.0,1.86]){
            local center=goal+::Vector(0,0,z);
            if(blinkTrace(center,center+rim,mask))return false;
        }
        if(blinkTrace(foot+::Vector(0,0,0.1),foot+::Vector(0,0,1.96),mask))return false;
    }
    blink.reason=8;
    // Safe-position Z can be the capsule centre. Compare its footprint
    // on the same floor, never substitute a moved or off-level destination.
    local safe=::QPhysic.GetSafePosition(goal.X,goal.Y,goal.Z+0.12,0.5);
    if(::QPhysic.GetSafePositionFailed(safe)){
        if(redux.map!=15 && redux.map!=16)return false;
    }else{
        local candidate=::Vector(safe);
        if(::fabs(candidate.Z-goal.Z)>1.1)return false;
        local projected=blinkFloor(candidate,0.18,1.23);
        if(!projected || projected.DistanceSq(goal)>=0.075)return false;
    }
    blink.reason=0;
    return true;
};
xr.blinkStep <- function(world,pc,data,now) {
    local b=blink;
    if(!pc || !data || !("blink" in data) || data.flat || !data.enabled || terminalState ||
       redux.vehicle || redux.fly || heldMask || !data.hands[1].valid) {
        b.id=b.state=0; b.pos=null; return;
    }
    local req=data.blink, area=world.GetArea(), actor=world.GetPC();
    if(!area || !actor || now<b.cooldown) { b.state=0;return; }
    local mask=EPhysicsLayer.All_LevelGeometryAndCreatures | EPhysicsLayer.EPL_Character | EPhysicsLayer.EPL_LevelStaticObstacles |
           EPhysicsLayer.EPL_LevelBlockerPlayerAndCharacter | EPhysicsLayer.EPL_LevelBlockerPlayer;
    local pivot=::Vector(actor.GetPosition());
    local feet=blinkFloor(pivot,0.22,1.18);
    if(!feet || pivot.Z-feet.Z>1.08 || pivot.Z-feet.Z< -0.18){
        b.id=req.id;b.state=2;b.reason=1;b.pos=pivot;return;
    }
    if(req.drop) {
        local valid=b.id==req.id && b.actor==pc.id && b.area==area && b.state==1 &&
            now>=b.last && now-b.last<=0.16 && b.from.DistanceSq(feet)<0.04;
        b.state=0;
        if(!valid || !blinkClear(feet,b.pos,mask)) return;
        b.cooldown=now+0.45;
        actor.SetPosition(b.pos+::Vector(0,0,0.025+(pivot.Z-feet.Z>0.35 ? pivot.Z-feet.Z : 0.0)));
        objectPulse(1);
        return;
    }
    if(b.id==req.id && now>=b.last && now-b.last<0.035) return;
    b.id=req.id;b.last=now;b.area=area;b.actor=pc.id;b.from=feet;b.state=0;b.pos=null;
    local view=::Quaternion(world.qm_CachedCameraOrientation),eye=::Vector(world.qm_CachedCameraPos);
    local start=eye+view.MulByVector(req.pos),dir=view.MulByVector(req.dir);
    if(blinkTrace(eye,start,mask))return;
    local p=start;
    for(local i=1;i<=27;i++){
        local t=0.04*i;
        local next=start+dir*(6.5*t)-::Vector(0,0,4.905*t*t);
        local hit=blinkTrace(p,next,mask);
        if(hit) {
            b.pos=hit; b.state=2;b.reason=1;
            local ground=blinkFloor(hit,0.1,0.14);
            if(ground && ground.DistanceSq(hit)<0.0064 && blinkClear(feet,ground,mask)) {
                b.pos=ground;b.state=1;
            }
            return;
        }
        p=next;
    }
};
xr.blinkPacket <- function(world) {
    local b=blink;
    if(!b.state || !b.pos) return "";
    local offset=::Quaternion(world.qm_CachedCameraOrientation).UnitInversed().MulByVector(b.pos-::Vector(world.qm_CachedCameraPos));
    return " T "+b.id+" "+b.state+" "+(100*offset.X).tointeger()+" "+(100*offset.Y).tointeger()+" "+(100*offset.Z).tointeger()+" P "+b.reason;
};
