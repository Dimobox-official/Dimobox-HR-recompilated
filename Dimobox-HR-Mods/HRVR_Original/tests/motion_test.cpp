#include "motion.hpp"
#include "mod_audio.hpp"
#include <cassert>
#include <sstream>
#include <string>
using namespace motion;
static VrPose pose(float x,float y,float z) { return {{x,y,z},{0,0,0,1},true}; }
static void swordTest(int main) {
    VrFrame f{};
    Motion m;
    f.head=pose(0,0,0);
    m.info.slot=3; m.info.mainHand=main;
    auto& a=f.hand[main]; auto& b=f.hand[1-main];
    auto& h=m.hands[main];
    a.grip=pose(.03f,-.2f,-.40f); b.grip=a.grip;
    // Touch aim and grip are different spaces. Aim points sideways.
    a.aim=a.grip; a.aim.q[1]=-.70710678f; a.aim.q[3]=.70710678f;
    auto step=[&](){m.update(f,.012f,true);};
    auto check=[&](float reach) {
        assert(length(m.tip-xyz(a.grip)-h.dir*reach)<.0001f);
        assert(std::abs(dot(h.dir,h.up))<.0001f && std::abs(length(h.up)-1)<.0001f);
        auto visual=f;
        m.fitToHandle(visual);
        for(int i=0;i<2;i++){
            auto& hand=visual.hand[i].grip;
            assert(length(xyz(hand)-xyz(f.hand[i].grip))<.00001f);
            if(m.info.twoHand) {
                auto facing=rotate(hand,{0,0,-1});
                assert(std::abs(dot(facing,h.dir))>.9999f);
                assert(std::abs(length(facing)-1.f)<.0001f);
            }
        }
    };
    step();step();
    assert(m.armed && h.dir.z<-.9999f);
    check(1.f);
    // The support is on the pommel side. Changing the grip must not
    // trigger a cut, even though the tip moves 7 cm in one frame.
    b.grip.p[2]+=.14f; b.squeeze=1;step();
    assert(m.info.twoHand && !m.swung && !m.armed && m.swingId==0);
    check(.93f);step();
    b.squeeze=0;step();
    assert(!m.info.twoHand && !m.swung && !m.armed);
    check(1.f);step();
    // Support nearest the guard. Use the exact grip span and roll.
    b.grip=a.grip;b.grip.p[0]+=.06f;b.grip.p[2]-=.08f;
    a.grip.q[2]=.70710678f; a.grip.q[3]=.70710678f;
    b.squeeze=1;step();
    assert(m.info.twoHand && !m.swung && m.swingId==0);
    assert(length(h.dir-Vec{.6f,0,-.8f})<.0001f && h.up.x<-.799f);
    check(1.05f);
    b.grip.ok=false;step();
    assert(!m.info.twoHand && !m.swung && !m.armed);
    check(1.f);
    // Reject too-wide and off-axis grips. Parallel controller-up needs
    // a stable perpendicular fallback to avoid an invalid rotation.
    a.grip=pose(.03f,-.2f,-.40f);
    for(Vec offset : {Vec{0,0,-.15f},Vec{.135f,0,0},Vec{0,0,-.04f}}) {
        b.grip=pose(.03f+offset.x,-.2f+offset.y,-.40f+offset.z);
        b.squeeze=0;step(); b.squeeze=1;step();
        assert(!m.info.twoHand && !m.swung);
    }
    b.grip=a.grip; b.grip.p[1]+=.10f;
    b.squeeze=0;step(); b.squeeze=1;step();
    assert(m.info.twoHand && h.dir.y>.9999f);
    check(1.05f);
    b.grip.p[2]+=.001f;step();
    assert(h.dir.y>.999f && !m.swung);
    b.squeeze=0;step();
    a.grip=a.aim;step();
    assert(h.dir.x>.9999f && h.up.y>.9999f);
    check(1.f);
    // A tilted and rolled head must not rotate a world-space hilt.
    f.head.q[0]=f.head.q[1]=f.head.q[2]=f.head.q[3]=.5f;
    b.grip=a.grip; b.grip.p[0]+=.09f; b.grip.p[1]+=.06f;
    b.squeeze=1;step();
    assert(m.info.twoHand);
    auto visual=f;m.fitToHandle(visual);
    auto shaft=unit(xyz(b.grip)-xyz(a.grip));
    for(auto& hand:visual.hand)
        assert(std::abs(dot(rotate(hand.grip,{0,0,-1}),shaft))>.9999f);
}
static void firearmTest(int side,int slot){
    Motion m; VrFrame f;
    m.info.mainHand=side;m.info.slot=slot;m.info.drawGun=true;
    f.head=pose(0,0,0);
    auto& h=f.hand[side];auto& o=f.hand[1-side];
    h.grip=h.aim=pose(.08f,-.21f,-.31f);
    o.grip=pose(.13f,-.19f,-.61f);
    auto tick=[&](){m.update(f,.012f,true);};
    tick();o.squeeze=1;tick();
    assert(m.info.twoHand && m.pulseMask==(1<<(1-side)) && !m.hands[1-side].grab);
    for(int k=0;k<3;++k){
        f.head.q[0]=f.head.q[2]=k*.2f;
        f.head.q[3]=std::sqrt(1-2*f.head.q[0]*f.head.q[0]);
        o.grip.p[0]+=.025f;tick();
        VrFrame drawn=f;
        m.fitToGun(drawn);
        auto& root=drawn.hand[side];
        auto forward=rotate(root.aim,{0,0,-1}),up=rotate(root.aim,{0,1,0});
        Vec front=xyz(drawn.hand[1-side].grip)-xyz(root.grip);
        assert(length(front-foregrip(slot,forward,up))<.00001f);
        assert(length(xyz(root.grip)-xyz(h.grip))<.00001f);
        assert(dot(unit(front),unit(xyz(o.grip)-xyz(h.grip)))>.99999f);
    }
    o.squeeze=0;tick();
    assert(!m.info.twoHand && m.info.mainHand==side && m.info.slot==slot);
    auto drawn=f;m.fitToGun(drawn);
    assert(length(xyz(drawn.hand[1-side].grip)-xyz(o.grip))<.00001f);
    o.squeeze=1;tick();assert(m.info.twoHand);
    o.grip.ok=false;tick();assert(!m.info.twoHand && m.info.slot==slot);
    o.grip.ok=true;tick();assert(!m.info.twoHand);
}
static void reloadTest(int main) {
    Motion m;
    VrFrame f{};
    auto& a=f.hand[main];auto& b=f.hand[1-main];
    f.head=pose(0,0,0);a.grip=a.aim=pose(0,-.3f,-.45f);
    b.grip=pose(.2f,-.4f,-.34f);
    m.info.mainHand=main;
    m.hl2=m.info.selectedId=m.info.hl2Weapon=1;
    auto& g=m.info;
    g.reserve=25;g.ammo=0;
    vrRigs[1]={{0,.04f,-.18f},{0,-.09f,.04f},{0,.04f,.02f},{},true};
    auto step=[&](){m.update(f,.012f,true);};
    auto buttons=[&](bool use=false){return m.loading.buttons(g,true,use,0,m.pulseMask);};
    step();step();
    assert(buttons(true)==152);
    m.loading.ack(g,1,128);
    b.grip=pose(.22f,-.1f,.07f);b.squeeze=1;step();
    assert(g.spare && !m.hands[1-main].grab && buttons()==8);
    b.grip.ok=false;step();step();
    b.grip=pose(.06f,-.445f,-.39f);step();
    assert(!g.spare && !g.twoHand && buttons()==40);
    assert(buttons()==40); // held until acknowledged
    m.loading.ack(g,2,0);g.ammo=18;
    b.squeeze=0;step();
    b.grip=pose(.06f,-.23f,-.43f);b.squeeze=1;step();
    assert(m.loading.cycling && !m.hands[1-main].grab);
    b.grip.p[2]+=.085f;step();
    assert(g.pull==1 && buttons()==8);
    b.squeeze=0;step();assert(buttons()==200);
    m.loading.ack(g,0,128);
    b.grip=pose(.06f,-.41f,-.43f);b.squeeze=1;step();
    assert(m.loading.removing && !m.hands[1-main].grab);
    b.grip.p[1]-=.10f;step();assert(buttons()==24);
    m.loading.ack(g,1,0);b.squeeze=0;step();
    g.reserve=0;b.grip=pose(.2f,-.1f,.12f);b.squeeze=1;step();
    assert(!g.spare);
    g.reserve=12;b.squeeze=0;step();b.squeeze=1;step();
    assert(g.spare);
    b.grip.ok=false;for(int i=0;i<36;i++)step();assert(!g.spare && buttons()==8);
    vrRigs[1]={};
    vrRigs[5]={{0,.05f,-.74f},{0,0,-.20f},{0,0,-.35f},{0,0,-.35f},true};
    m.hl2=g.selectedId=g.hl2Weapon=5;g.ammo=4;
    b.grip=pose(0,-.3f,-.8f);b.squeeze=0;step();b.squeeze=1;step();
    assert(g.twoHand);
    m.loading.ack(g,2,128);step();
    assert(!g.twoHand && m.loading.cycling);
    b.grip.p[2]+=.11f;step();assert(g.pull==1 && buttons()==8);
    b.grip.p[2]-=.11f;step();assert(buttons()==72 && g.twoHand);
    vrRigs[5]={};
}
int main() {
    reloadTest(0);reloadTest(1);
    {
        EjectButton button;
        assert(!button.update(1,true,.02f) && !button.update(1,false,.02f));
        assert(!button.update(1,true,.02f) && button.update(1,false,.09f));
        assert(!button.update(1,true,.02f) && !button.update(1,true,.28f) && button.crouch);
        assert(!button.update(1,false,.02f) && !button.crouch);
        Motion m;
        VrFrame f{};
        f.head=pose(0,0,0);f.hand[1].grip=f.hand[1].aim=pose(0,-.2f,-.5f);
        f.hand[0].grip=pose(0,-.2f,-.81f);
        auto off=[&](){m.update(f,.016f,true);return m.alternate(f,true,.016f);};
        off();f.hand[0].trigger=1;assert(!off());
        f.hand[0].squeeze=1;for(int i=0;i<10;i++)assert(!off());
        assert(m.info.twoHand);
        f.hand[0].trigger=0;assert(!off());
        f.hand[0].trigger=1;assert(off());
        f.hand[0].trigger=0;for(int i=0;i<6;i++)off();
        f.hand[0].squeeze=0;for(int i=0;i<10;i++)assert(!off());
        f.hand[0].trigger=0;off();f.hand[0].trigger=1;
        for(int i=0;i<5;i++)off();
        assert(off());
        vrRigs[1].ready=true;
        Feedback msg;msg.hl2=m.hl2=1;m.accept(msg);msg.loadPhase=1;m.accept(msg);off();
        assert(m.info.drop.release.ok && m.info.drop.id==1);
        m.info.shotAge=.016f;auto visual=f;m.fitToGun(visual);
        assert(visual.hand[1].grip.p[2]>-.49f && rotate(visual.hand[1].aim,{0,0,-1}).y>.04f);
        int hits=0;for(int i=0;i<50;i++){off();hits+=m.dropSound;}
        assert(hits==1 && !m.info.drop.id);
        visual=f;m.fitToGun(visual);assert(visual.hand[1].grip.p[2]==-.5f);
        vrRigs[1]={};
        mods::Audio sounds;
        if(std::ifstream("build/dimobox_hlvr_audio1.dat")){
            assert(sounds.loadVR("build/dimobox_hlvr_audio1.dat")>=6);
        }
    }
    Blink testBlink;
    assert(!testBlink.step(true,0,1,.01f,false)); // no launch from held stick
    assert(!testBlink.step(true,0,0,.01f,false));
    assert(testBlink.step(true,0,.95f,.01f,false) && testBlink.aiming);
    assert(testBlink.step(true,0,0,.01f,false) && !testBlink.confirm);
    testBlink.step(true,0,0,.01f,false);testBlink.step(true,0,1,.01f,false);
    assert(testBlink.step(true,0,0,.01f,true) && testBlink.confirm>0);
    testBlink.step(false,0,0,.01f,true); assert(!testBlink.confirm && !testBlink.aiming);
    testBlink.step(true,0,0,.01f,false);
    testBlink.step(true,0,.9f,.01f,false);
    assert(testBlink.step(true,0,.9f,.01f,true,true,true) && testBlink.confirm>0 && !testBlink.aiming);
    assert(testBlink.step(true,0,0,.15f,false,false,true) && testBlink.lockTrigger);
    assert(!testBlink.step(true,0,0,.01f,false) && !testBlink.lockTrigger);
    {
        iw5::ready=true;
        auto& rig=mwRigs[56-iw5::first];
        rig.ready=true;rig.slide={0,-.04f,-.32f};rig.port={0,-.04f,-.27f};
        GloveInfo g;g.mainHand=1;g.hl2Weapon=3;g.selectedId=56;g.ammo=0;g.reserve=3;
        ManualLoad load;Hand main,off;main.valid=off.valid=true;
        int pulses=0;
        auto grip=[&](Vec p,bool press,bool held=true){
            bool used=false;off.pos=p;
            load.move(g,main,off,p,true,press,held,used,pulses,.012f);
        };
        grip(rig.slide,true);grip(rig.slide+Vec{0,0,-.09f},false);
        assert((load.pending&112)==16);
        load.ack(g,1,128);grip({},false,false);
        grip({-.22f,0,.09f},true);assert(g.spare);
        grip(rig.port,false);assert(!g.spare && (load.pending&112)==32);
        load.ack(g,2,0);g.ammo=1;grip({},false,false);
        grip(rig.slide+Vec{0,0,-.09f},true);grip(rig.slide,false);
        assert(g.pull>.92f);grip({},false,false);
        assert((load.pending&112)==64);
        load.ack(g,0,128);assert(!load.pending && !g.loadPhase);
        rig={};iw5::ready=false;
    }
    for(int phase:{1,2}){
        GloveInfo g;g.hl2Weapon=2;g.loadPhase=phase;
        ManualLoad load;int pulses=0;
        auto move=[&](float x,bool spin=false){load.revolver(g,pose(x,0,0),true,spin,.02f,pulses);};
        move(0);move(.002f);assert(!load.pending);
        move(.04f);move(.08f);assert((load.pending&112)==64);
        load.ack(g,0,128);
        move(.08f,true);move(.08f,true);assert(!g.spin);
        for(int i=0;i<12;i++)load.revolver(g,pose(.08f,i%2?.034f:0,0),true,true,.02f,pulses);
        assert(g.spin!=0 && load.angular>9 && load.buttons(g,true,false,1,pulses)==8);
        float speed=load.angular;
        for(int i=0;i<6;i++)load.revolver(g,pose(.08f,.034f,0),true,true,.02f,pulses);
        assert(load.angular<speed && load.angular>0);
        move(.08f,false);assert(!g.spin && !load.pending);
    }
    for(int h=0;h<2;++h)for(int slot=1;slot<=2;++slot)firearmTest(h,slot);
    swordTest(0);swordTest(1);
    VrFrame f;
    f.head=pose(0,0,0);
    VrHand& l=f.hand[0]; VrHand& r=f.hand[1];
    r.grip=r.aim=pose(.2f,-.2f,-.32f);l.grip=l.aim=pose(-.20f,-.23f,-.42f);
    Motion m;
    auto step=[&](){m.update(f,.012f,true);};
    step();
    assert(!m.triggerBlock);
    r.grip=pose(.24f,-.69f,-.02f);r.squeeze=1;r.trigger=1;step();
    assert(m.info.slot==0 && m.triggerBlock && m.selectId==1 && !m.hands[1].grab);
    step();assert(m.info.slot==0 && m.selectId==1);
    r.grip=pose(.2f,-.2f,-.32f);r.squeeze=0;step();
    r.squeeze=1;step();assert(m.hands[1].grab&&m.hands[1].fist);
    r.squeeze=r.trigger=0;step();l.grip=pose(-.24f,-.69f,-.02f);l.squeeze=1;step();
    assert(m.info.slot==2 && m.info.mainHand==0 && m.selectId==2);
    l.grip=pose(-.1f,-.2f,-.26f);l.squeeze=0;step();
    r.grip=pose(-.08f,-.17f,-.55f);r.squeeze=1;step();
    assert(m.info.twoHand && !m.hands[1].grab && m.hands[0].dir.x>.02f);
    r.squeeze=0;step();assert(!m.info.twoHand);
    r.grip=pose(.14f,-.08f,.15f);r.squeeze=1;step();
    assert(m.info.slot==3 && m.info.mainHand==1 && m.info.nearSlot[1]==3);
    r.grip=pose(.1f,-.2f,-.33f);r.squeeze=0;step();step();
    r.grip.p[0]+=.09f;step();assert(m.swung && m.swingId==1);
    r.grip.p[0]+=.09f;step();assert(!m.swung && m.swingId==1);
    r.grip.ok=false;step();
    r.grip=pose(.14f,-.08f,.15f);r.squeeze=1;step();
    assert(!m.selected&&m.info.slot==3&&!m.swung);
    f.head.p[0]=.4f;step();assert(length(m.lean)<.281f);
    m.suspend();assert(!m.hands[1].valid && !m.info.twoHand && !length(m.lean));
    assert(Wheel::sector(31,0,1)==1 && Wheel::sector(31,1,0)==2);
    assert(Wheel::sector(21,0,1)==1 && Wheel::sector(21,1,-.5f)==3 && Wheel::sector(21,-1,-.5f)==5);
    assert(!Wheel::sector(31,.30f,.30f) && !Wheel::sector(0,1,0));
    auto& w=m.wheel; auto& info=m.info;
    info.modeMask=21;info.modeCurrent=1;info.slot=1;
    auto tick=[&](){return w.step(info,f,true,.06f);};
    r.click=true;tick();r.click=false;assert(tick()&&!w.modeId&&!info.wheel);
    r.click=true;tick();tick();tick();tick();assert(info.wheel && info.modeSelected==1);
    r.sx=1;r.sy=-.5f;tick();assert(w.moved&&info.modeSelected==3);
    r.click=false;assert(!tick() && w.confirmed&&w.modeChoice==3&&w.modeId==1&&w.waitCenter);
    tick();assert(!w.confirmed && !info.wheel && w.modeId==1);
    r.sx=r.sy=0;tick();assert(!w.waitCenter);
    r.click=true;r.sx=-1;tick();assert(info.wheel && info.modeSelected==5);
    r.grip.ok=false;tick();r.click=false;assert(!tick()&&!w.confirmed&&!info.wheel&&w.modeId==1);
    r.grip.ok=true;r.click=true;r.sx=1;tick();info.slot=2;tick();r.click=false;
    assert(!tick()&&!w.confirmed&&w.modeId==1);
    Feedback feedback;
    assert(feedback.read("51 1 4 2 0 2 62 81 140 0 3 0 21 3 0 1000 1 700 80 375 12 1 6 19518898 3 0 0 0 -1 0 0 0 0 0"));
    Motion station;
    station.accept(feedback);
    assert(station.info.skillPoints==12 && station.info.terminal==1);
    assert(station.info.achievementIndex==19518898 && station.info.achievementStars==3);
    station.info.achievementAge=1.f;
    station.accept(feedback);
    assert(station.info.achievementAge==1.f);
    VrHand touch{};
    touch.grip.ok=true;
    auto& ui=station.terminal;
    ui.update(1,touch,true);assert(!ui.button);
    ui.update(1,touch,false);ui.update(1,touch,true);assert(ui.button==1);
    touch.b1=true;ui.update(2,touch,false);assert(!ui.button);
    touch.b1=false;ui.update(2,touch,false);
    touch.b1=true;ui.update(2,touch,false);assert(ui.button==2);
    touch.grip.ok=false;ui.update(2,touch,false);assert(!ui.button);
    touch.grip.ok=true;ui.update(2,touch,false);assert(!ui.button);
    touch.b1=false;ui.update(2,touch,false);
    touch.b2=true;ui.update(2,touch,false);assert(ui.button==3);
    ui.update(0,touch,false);assert(!ui.button && ui.blocked);
    assert(!feedback.read("51 1 4 2 0 2 62 81 140 0 3 0 21 3 0 1000 1 700 80 375 1 4 6 19518898 3 0 0 0 -1 0 0 0 0 0"));
    assert(!feedback.read("51 1 4 2 0 2 62 81 140 0 3 0 21 3 0 1000 1 700 80 375 1 1 6 19518898 4 0 0 0 -1 0 0 0 0 0"));
    assert(feedback.staminaFraction==375);
    assert(feedback.ammoFraction==700 && feedback.xpFraction==80);
    assert(feedback.modeCurrent==3 && feedback.shots==4 && feedback.health==62);
    assert(!feedback.read("51 1 4 2 0 2 62 81 140 0 3 0 80 3 0 1000 0 20 0 0 0 0 0 0 0 0 0 0 -1 0 0 0 0 0"));
    assert(!feedback.read("51 1 4 2 0 2 62 81 140 0 3 0 21 3 0 1001 0 0 0 0 0 0 0 0 0 0 0 0 -1 0 0 0 0 0"));
    assert(!feedback.read("51 1 4 2 0 2 62 81 140 0 3 0 21 3 0 1000 1 700 80 1001 0 0 0 0 0 0 0 0 -1 0 0 0 0 0"));
    assert(feedback.read("52 1 4 2 0 3 62 81 140 0 3 0 0 0 1 480 0 0 0 375 0 0 0 0 0 0 0 0 -1 0 0 0 0 0"));
    Motion blade;
    blade.overlay=true;
    blade.accept(feedback);
    assert(blade.info.drawBlade && std::abs(blade.info.bladeFraction-.48f)<.001f);
    assert(std::abs(blade.info.staminaFraction-.375f)<.001f);
    blade.suspend();assert(!blade.info.drawBlade && blade.info.health==-1);
    Motion punch;
    punch.info.slot=0;
    VrFrame fists;
    fists.head=pose(0,0,0);
    fists.hand[0].grip=pose(-.22f,-.2f,-.3f);
    auto action=[&](){punch.update(fists,.012f,true);};
    action();fists.hand[0].trigger=fists.hand[0].squeeze=1;
    action();action();fists.head.p[0]=.12f;fists.head.q[1]=fists.head.q[3]=.70710678f;action();
    assert(!punch.punches[0].id);
    fists.hand[0].grip.p[2]-=.05f; action();action();
    fists.hand[0].grip.p[2]-=.05f; action();
    assert(punch.punches[0].id==1 && !punch.punches[1].id);
    fists.hand[0].grip.ok=false;action();fists.hand[0].grip.ok=true;action();
    assert(punch.punches[0].id==1);
    assert(!feedback.read("51 1 4 2 0 2 62 81"));
    char data[640];int n=m.encode(data,sizeof data,42,true,0,0,false,{0,0,-1});
    assert(n>0 && n<640);
    std::istringstream read(data);std::string value;int fields=0;
    while(read>>value) ++fields;
    assert(fields==51 && value=="0");
    assert(std::string(data).substr(n-6)==" 185 0");
    std::string base="52 1 4 2 0 3 62 81 140 0 3 0 0 0 1 480 0 0 0 375 0 0 0 0 0 0 0 0 -1 0 0 0 0 0";
    assert(feedback.read((base+" 16 851 1 1476 2").c_str()) && feedback.reduxMap==16 && feedback.reduxId==851 && feedback.reduxCount==1476 && feedback.vehicle==2);
    assert(feedback.read((base+" 16 851 2 1476 0 1234 4").c_str()) && feedback.laserCm==1234 && feedback.reduxReason==4);
    auto death=base+" 16 851 1 1476 0 0 0 0 0 0 3 D";
    assert(!feedback.read(death.c_str()));death[3]='0';
    assert(feedback.read(death.c_str()) && feedback.dying && !feedback.game);
    assert(feedback.read(base.c_str()) && !feedback.dying);
    const auto targetBase=base+" 16 851 1 1476 0 0 0 0 0 0 3 T ";
    assert(feedback.read((targetBase+"25 1 -80 260 -150 R 0").c_str()) && feedback.blinkId==25 && feedback.bz==-150);
    assert(feedback.read((targetBase+"25 2 50 140 -12 P 4 R 0").c_str()) && feedback.blinkReason==4);
    assert(!feedback.read((targetBase+"25 2 50 140 -12 P 9").c_str()));
    assert(!feedback.read((targetBase+"25 1 50 1400 -12").c_str()));
    const auto radarBase=base+" 16 851 1 1476 0 0 0 0 0 0 3 R ";
    assert(feedback.read((radarBase+"2 100 40402").c_str()) && feedback.radarCount==2 && feedback.radar[1]==40402);
    for(auto invalid:{"17","1 -1","2 43","1 80802","0 extra"})assert(!feedback.read((radarBase+invalid).c_str()));
    assert(feedback.read((base+" 16 851 1 1476 0 0 0 0 0 0 3").c_str()) && feedback.cheats==3);
    assert(!feedback.read((base+" 16 851 1 1476 0 0 0 0 0 0 4").c_str()));
    for(auto invalid:{" 16 851 1"," 17 1 1 1 0"," 2 -1 0 2 0"," 2 1 1 9000 0"," 1 1 1 9 2 x"," 1 1 1 9 3"})
        assert(!feedback.read((base+invalid).c_str()));
    auto xp=base+" 16 851 1 1476 0 0 0 0 0 0 3 E ";
    Motion hud;
    assert(feedback.read((xp+"1000 2 M 1 128 R 1 100").c_str()) && feedback.kills==2 && feedback.radarCount==1);
    hud.accept(feedback);assert(hud.info.xpGain==0);
    assert(feedback.read((xp+"1050 3").c_str()));hud.accept(feedback);
    assert(hud.info.xpGain==50 && hud.info.kills==3);
    hud.accept(feedback);assert(hud.info.xpGain==50);
    assert(feedback.read((xp+"1100 4").c_str()));hud.accept(feedback);
    assert(hud.info.xpGain==100);
    assert(feedback.read((xp+"50 0").c_str()));hud.accept(feedback);assert(!hud.info.xpGain);
    assert(!feedback.read((xp+"-1 0").c_str()) && !feedback.read((xp+"2 -2").c_str()));
    std::string extLoad=base+" 16 851 1 1476 0 0 0 0 0 0 3 M ";
    assert(feedback.read((extLoad+"2 128 R 1 40402").c_str()) && feedback.loadPhase==2 &&
           feedback.loadToken==128 && feedback.radarCount==1);
    assert(!feedback.read((extLoad+"0 64").c_str()) && !feedback.read((extLoad+"3 0").c_str()));
    {
        WeaponCatalog tools; tools.physics=true;
        Motion gun;gun.info.catalog=&tools;
        Feedback msg;msg.hl2=gun.hl2=WeaponCatalog::physgun;msg.reserve=325;
        gun.accept(msg);assert(gun.info.drawGun && gun.info.hl2Weapon==10 && gun.info.selectedId==21);
        assert(!gun.info.manualLoad && gun.info.reserve==325);
        msg.hl2=gun.hl2=10;gun.accept(msg);assert(gun.info.selectedId==10);
    }
    for(int id:{10,WeaponCatalog::physgun})for(int main:{0,1}){
        WeaponCatalog tools;tools.physics=true;
        Motion gun;gun.info.catalog=&tools;gun.info.mainHand=main;
        Feedback msg;msg.hl2=gun.hl2=id;gun.accept(msg);
        VrFrame f{};f.head=pose(0,0,0);
        f.hand[main].grip=f.hand[main].aim=pose(0,-.2f,-.5f);
        auto& off=f.hand[1-main];
        auto step=[&](){gun.update(f,.016f,true);return gun.alternate(f,true,.016f);};
        off.grip=pose(main?-.22f:.22f,-.20f,-.625f);
        step();off.squeeze=1;
        for(int i=0;i<12;++i)assert(!step());
        assert(gun.info.twoHand && !gun.hands[1-main].grab && gun.info.pull==0);
        off.grip.p[2]+=.067f;
        assert(step() && gun.info.pull>.99f && (gun.pulseMask&(1<<(1-main))));
        assert(step() && !gun.pulseMask);
        auto view=f;gun.fitToGun(view);
        assert(dot(rotate(view.hand[main].aim,{0,0,-1}),{0,0,-1})>.999f);
        assert(view.hand[1-main].grip.p[2]>-.61f);
        off.grip.p[2]-=.067f;assert(!step());
        off.trigger=1;assert(step());
        off.grip.ok=false;assert(!step() && !gun.info.twoHand);
        off.grip.ok=true;assert(!step() && !gun.info.twoHand);
    }
    assert(arsenalSector(0,0,7)==7);
    for(int count=14;count<=21;count++)for(int id=0;id<count;id++){
        float a=id*6.28318530718f/count;
        assert(arsenalSector(sinf(a),cosf(a),0,count)==id);
    }
    FILE* file=std::fopen("build/touch-packet.txt","wb");assert(file);
    std::fwrite(data,1,n,file);std::fclose(file);
    puts("PASS Touch: holsters, fists, handedness, support, blade, loss, feedback and radial menu");
}
