#pragma once
#include <d3d11.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace reshade::api { struct effect_runtime; }

struct ModOptions {
    bool hl2=false, sandbox=false, english=false;
    int map=0; // 1/2 Dimobox, 3/4 Redux arenas, 5/6 Redux imports.
    bool assetsHL2=true, assetsMaps=true;
    std::vector<std::pair<std::wstring,bool>> scripts;
    bool reduxActive=false,reduxMaps=false;
    int spawn=0,reduxResult=0; // Controls consumes spawn. UI consumes result 1/2.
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
    // Feed normalized controller pointer each frame, or (-1,-1,false) when
    // invalid. If true, do not forward this trigger to the underlying game.
    bool point(float u,float v,bool held);
    void navigate(bool up,bool down,bool select,bool back,bool shortcut,float pageStick=0);
    bool draw(reshade::api::effect_runtime* runtime,ID3D11Texture2D* target,
              bool mainMenu,bool vr,ModOptions& options);
private:
    struct State;
    std::unique_ptr<State> state_;
};
