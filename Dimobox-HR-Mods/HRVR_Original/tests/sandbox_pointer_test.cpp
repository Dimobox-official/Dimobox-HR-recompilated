// Standalone test, no window or desktop input required.
#include "../sandbox/sandbox_pointer.h"
#include <cassert>
#include <cstdio>

namespace {
struct State {
    bool inMenu=false, upgradeOpen=false, loadPending=false, fboFail=false;
    int introIdx=-1, W=0, H=0;
    struct { bool open=false; } sb;
    struct { bool on=false; } defeat;
    struct { bool on=false; bool active() const { return on; } } load;
    struct { struct { bool cardboard=false; } flags; } menu;
};

// Stub the platform host for the real capture transition in bindings.inc.
int gWnd=1, foreground=1, capture=0, gHrCursor=7, cursor=0;
bool gWantCapture=false, gTouchDown=false, gFocus=true, gMinimized=false;
int GetCapture(){return capture;}
int GetForegroundWindow(){return foreground;}
void ReleaseCapture(){capture=0;}
void SetCursor(int id){cursor=id;}
void applyCapture(){if(gWantCapture)gTouchDown=false;}
enum {VK_OEM_MINUS=189,VK_OEM_PLUS=187,VK_OEM_4=219,VK_OEM_6=221,VK_OEM_5=220};
int mapKey(int k,int){return k;}
int GetPrivateProfileIntA(const char*,const char*,int key,const char*){return key;}
#include "../sandbox/bindings.inc"
}

int main(){
    State a;
    assert(sbMouseLook(a,false));
    assert(!sbMouseLook(a,true));
    for(bool* open:{&a.inMenu,&a.upgradeOpen,&a.sb.open,&a.defeat.on,&a.load.on,&a.loadPending}){
        *open=true;
        assert(!sbMouseLook(a,false));
        cursor=0;
        dimoboxMouseMode(sbMouseLook(a,false));
        assert(!gWantCapture && cursor==gHrCursor);
        *open=false;
        capture=gWnd;
        gTouchDown=true;
        dimoboxMouseMode(sbMouseLook(a,false));
        assert(gWantCapture && !capture && !gTouchDown);
    }
    a.introIdx=0;
    assert(!sbMouseLook(a,false));
    foreground=capture=2; cursor=0; gTouchDown=true;
    dimoboxMouseMode(false);
    assert(!cursor);
    dimoboxMouseMode(true);
    assert(capture==2);

    for(auto size: {std::pair{1024,768},std::pair{1280,720},std::pair{1920,1080},std::pair{3440,1440}}){
        a.W=size.first; a.H=size.second;
        for(int mode=0;mode<3;mode++){
            a.menu.flags.cardboard=mode!=0;
            a.fboFail=mode==2;
            const SbLayout l=sbPointerLayout(a);
            assert(l.x*2+l.w==(mode==1?a.W/2:a.W));
            const float top=l.y+l.h*.184f;
            for(int i=0;i<sbTabCount;i++)
                assert(l.hit(l.x+.5f*l.tab,top+(.044f+i*sbTabPitch)*l.h)==20+i);
            for(int i=0;i<9;i++){
                const float x=l.x+l.tab+l.gap+(i%3)*(l.step+l.gap);
                const float y=top+(i/3)*(l.r+l.gap);
                assert(l.hit(x+l.step*.5f,y+l.r*.5f)==i);
                assert(l.hit(x+l.step+l.gap*.5f,y+l.r*.5f)==-1);
                assert(l.hit(x+l.step*.5f,y+l.r+l.gap*.5f)==-1);
            }
            assert(l.hit(l.x+l.w-.08f*l.h,l.y+.08f*l.h)==99);
            assert(l.hit(-1,-1)==-1);
        }
    }
    assert(SbLayout(0,0).hit(0,0)==-1);
    std::puts("Sandbox pointer tests passed, including menu capture, 11 tabs, 9 tiles and Close.");
}
