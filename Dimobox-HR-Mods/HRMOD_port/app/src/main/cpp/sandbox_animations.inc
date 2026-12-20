static constexpr int sbAnimations=sbTabCount-1;

void Sandbox::stopPreview(Game& g){
    if(!g.playerAnimations.active())return;
    g.playerAnimations.stop();
    third=beforePreview;
}

void Sandbox::previewAction(App& a,int button){
    auto& g=a.game;
    auto& lib=g.playerAnimations;
    if(button==7 && lib.active()){
        stopPreview(g);
        message(a,"Просмотр завершён");
        if(open)toggle(a);
        return;
    }
    if(button>=6){lib.changePage(button);return;}
    if(ride>=0 || a.fly){message(a,"Выйди из транспорта и выключи полёт");return;}
    int row=lib.page*6+button;
    if(row<0 || row>=int(lib.names.size()))return;
    bool first=!lib.active();
    if(!lib.play(a.A,g.bodyModel.sk,row)){message(a,"Не удалось открыть анимацию");return;}
    if(first)beforePreview=third;
    if(held>=0)grab(a,false);
    third=true;
    beam=false;
    g.avatarView=2;
    message(a,lib.names[row]);
    if(open)toggle(a);
}

#ifdef HR_PC
void Sandbox::auditAnimations(App& a){
    auto& g=a.game;
    auto& lib=g.playerAnimations;
    auto& sk=g.bodyModel.sk;
    int passed=0;
    std::vector<Xform> pose;
    std::vector<float> world,palette;
    for(int i=0;i<int(lib.names.size());++i){
        bool ok=lib.play(a.A,sk,i);
        if(ok)for(float fraction:{0.f,.5f,1.f}){
            lib.current.sample(hr::AvatarRig::period(&lib.current)*fraction,false,sk,pose);
            skinPalette(sk,pose,world,palette);
            ok=ok && palette.size()==sk.names.size()*16;
            for(float v:palette)if(!std::isfinite(v))ok=false;
        }
        if(ok)++passed;
        else LOGI("player clip failed: %s",lib.names[i].c_str());
    }
    lib.stop();
    LOGI("player library: %d/%zu sampled, bones=%zu",passed,lib.names.size(),sk.names.size());
}
#endif
