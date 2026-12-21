#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdlib>

// WARP regression fixture. Render the same pose under a dim warm light
// and count darkened pixels, ignoring the background and emissive details.
struct TestRoomLight {
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> light;
    explicit TestRoomLight(ID3D11Device* device) {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        D3D11_TEXTURE2D_DESC td{};
        td.Width=td.Height=td.ArraySize=td.MipLevels=td.SampleDesc.Count=1;
        td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        unsigned dark=0xff121b30;
        D3D11_SUBRESOURCE_DATA bytes{&dark,4,0};
        if(FAILED(device->CreateTexture2D(&td,&bytes,&texture)) ||
           FAILED(device->CreateShaderResourceView(texture.Get(),nullptr,&light)))std::abort();
    }
    template<class Info,class Render,class Frame>
    bool affects(Info& info,Render& render,const Frame& base,int side=0) const {
        auto saved=info.sceneLight;
        info.sceneLight=light.Get();
        auto shadow=render(side);
        info.sceneLight=saved;
        int darker=0;
        for(size_t p=0;p<base.bgra.size();++p)
            if(base.bgra[p]!=base.bgra[0] && (base.bgra[p]&255)>(shadow.bgra[p]&255)+3)++darker;
        return darker>base.pixels/10;
    }
};
