#pragma once
#include <d3d11.h>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace reshade::api { struct effect_runtime; }

// ReShade 6.8 reports pixels relative to the game client, even while the game
// sees a stationary cursor. Negative coordinates outside the client wrap to uint32.
struct MenuMouse {
    bool draining=false;
    static bool normalize(uint32_t x,uint32_t y,int width,int height,float& u,float& v) {
        u=v=-1;
        if(width<=0 || height<=0 || x>=uint32_t(width) || y>=uint32_t(height))return false;
        u=float(x)/width; v=float(y)/height;
        return true;
    }
    // Keep an action that closed the panel from becoming a shot while held.
    bool capture(bool panel,bool held) {
        draining=held && (panel || draining);
        return panel || draining;
    }
};

struct ModOptions {
    bool hl2=false, sandbox=false, english=false;
    int map=0; // 1/2 Dimobox, 3/4 Redux arenas, 5/6 Redux imports.
    bool assetsHL2=true, assetsMaps=true;
    std::vector<std::pair<std::wstring,bool>> scripts;
    bool range=false;
    bool reduxActive=false,reduxMaps=false;
    int cheats=0,spawn=0,reduxResult=0,reduxReason=0;
    // Category, display name. IDs are 100 + index in this unfiltered list.
    std::vector<std::pair<std::string,std::string>> catalog;
};

// Draw on the Redux back buffer before copying it to the VR eyes.
// The caller owns persistence and provides only this launch mode's settings.
class ModMenu {
public:
    ModMenu();
    ~ModMenu();
    bool init(ID3D11Device* device);
    bool open() const;
    bool swallowingClick() const;
    // Feed normalized controller pointer each frame, or (-1,-1,false) when
    // invalid. If true, do not forward this trigger to the underlying game.
    bool point(float u,float v,bool held);
    void navigate(bool up,bool down,bool select,bool back,bool shortcut,float pageStick=0);
    bool draw(reshade::api::effect_runtime* runtime,ID3D11Texture2D* target,
              bool mainMenu,bool vr,ModOptions& options,ID3D11Texture2D* spawnSurface=nullptr);
private:
    struct State;
    std::unique_ptr<State> state_;
};
