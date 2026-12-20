#pragma once
#include <algorithm>

// Screen geometry is identical for touch, controller navigation and desktop clicks.
static const char* const sbTabs[]={"Инструменты","Объекты","NPC","Мир и свет","Half-Life 2","Игрок и читы","Погода","HL2 и физика","Каталог HL2","Враги и боссы","Анимации"};
static constexpr int sbCatalogTab=8;
static constexpr int sbTabCount=int(sizeof(sbTabs)/sizeof(sbTabs[0]));
static constexpr float sbTabPitch=.652f/sbTabCount;
struct SbLayout {
    float x,y,w,h,tab,step,r,gap;
    SbLayout(int width,int height) {
        h=height*.846f;w=std::min(width*.9f,h*1.83f);x=(width-w)*.5f;y=(height-h)*.5f;
        tab=w*.216f;gap=h*.018f;step=(w-tab-4*gap)/3;r=.198f*h;
    }
    int hit(float mx,float my)const{
        float u=mx-x,v=my-y;
        if(h<=0||step<=0||v<0||u<0||u>w||v>h)return -1;
        if(v<.152f*h && u>w-.17f*h)return 99;
        v-=h*.184f;
        if(v<0)return -1;
        if(u<tab&&v<.652f*h)return 20+std::min(sbTabCount-1,int(v/(sbTabPitch*h)));
        u-=tab+gap;
        int col=int(u/(step+gap)),row=int(v/(r+gap));
        if(u>=0&&col<3&&row<3&&u-col*(step+gap)<step&&v-row*(r+gap)<r)return row*3+col;
        return -1;
    }
};

template<class State>
bool sbMouseLook(const State& a,bool vr) {
    return !vr && !a.inMenu && !a.upgradeOpen && !a.sb.open && !a.defeat.on &&
           !a.load.active() && !a.loadPending && a.introIdx<0;
}

template<class State>
SbLayout sbPointerLayout(const State& a) {
    // cbMenuX maps either Cardboard eye to the same half-width UI.
    return SbLayout(a.menu.flags.cardboard && !a.fboFail ? a.W/2 : a.W,a.H);
}
