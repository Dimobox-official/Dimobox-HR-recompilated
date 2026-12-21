#include "motion.hpp"
#include <cassert>
using namespace motion;

int main() {
    for(int id=1;id<=13;++id) for(int h=0;h<2;++h) {
        const bool club=id==9||id==12;
        const bool longGun=(id>=3 && id<=7)||id==10;
        Motion m;
        m.info.mainHand=h;m.info.slot=club?3:1;
        m.info.hl2Weapon=id;m.info.drawGun=!club;m.info.drawBlade=club;
        VrFrame f{};
        f.head=basis({},{0,0,-1},{0,1,0});
        auto& main=f.hand[h];
        auto& other=f.hand[1-h];
        auto tick=[&](){m.update(f,.012f,true);};
        main.grip=main.aim=basis({.04f,-.2f,-.3f},{0,0,-1},{0,1,0});
        const auto front=frontGrip(1,id);
        assert((front.reach>0)==longGun);
        const auto delta=id==10?front.offset({0,0,-1},{0,1,0},h):longGun?Vec{.035f,front.height,-front.reach}:Vec{0,0,club?-.10f:-.33f};
        other.grip=basis(xyz(main.grip)+delta,{0,0,-1},{0,1,0});
        tick();other.squeeze=1;tick();
        assert(m.info.twoHand==(longGun || id==9));
        if(club){
            Vec expected=id==9?Vec{0,-.16256f,-.5243f}:Vec{0,0,-.4346f};
            assert(length(m.tip-xyz(main.grip)-expected)<.0001f);
        }
        if(id<=2){
            other.squeeze=0;tick();
            other.grip.p[2]=main.grip.p[2]-.08f;
            other.squeeze=1;tick();
            assert(m.info.twoHand && !m.hands[1-h].grab);
            auto view=f;m.fitToGun(view);
            assert(length(xyz(view.hand[1-h].grip)-xyz(main.grip))<.075f);
        }
        if(longGun) {
            f.head=basis({},{.2f,.17f,-1},{.2f,1,.3f});
            tick();
            auto view=f;
            m.fitToGun(view);
            auto& trigger=view.hand[h];
            auto& support=view.hand[1-h];
            Vec forward=rotate(trigger.aim,{0,0,-1}),up=rotate(trigger.aim,{0,1,0});
            Vec span=xyz(support.grip)-xyz(trigger.grip);
            assert(length(xyz(trigger.grip)-xyz(main.grip))<.00001f);
            if(id==10){
                assert(length(span-front.offset(forward,up,h))<.00001f);
                assert(dot(rotate(support.grip,{0,0,-1}),cross(forward,up))*(h?-1.f:1.f)>.999f);
            }else if(id==5){
                assert(length(span-foregrip(1,forward,up,id))<.032f);
                assert(dot(span,up)<front.height);
            }else{
                assert(length(span-foregrip(1,forward,up,id))<.00001f);
                assert(dot(unit(span),unit(delta))>.9999f);
            }
            if(id!=10)assert(dot(rotate(support.grip,{0,0,-1}),front.vertical?up:forward)>.9999f);
            other.grip.ok=false;tick();
            assert(!m.info.twoHand);
        }
        other.squeeze=0;tick();
        main.grip=basis({.24f,-.69f,-.02f},{0,0,-1},{0,1,0});
        main.squeeze=1;tick();
        assert(m.selected && m.info.nearSlot[h]==1 && m.info.slot==1 && !m.hl2);
        main.squeeze=0;tick();
        main.grip.p[0]=-.24f;main.squeeze=1;tick();assert(m.info.slot==2);
        main.squeeze=0;tick();
        main.grip=motion::basis({0,-.08f,.16f},{0,0,-1},{0,1,0});main.squeeze=1;tick();
        assert(m.info.slot==3);
    }
}
