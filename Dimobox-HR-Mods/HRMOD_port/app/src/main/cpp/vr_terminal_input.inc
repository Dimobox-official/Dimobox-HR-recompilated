    if(a.upgradeOpen){
        if(a.terminal.lastSelection!=-2){
            float hp[3],hf[3];vrPos(f.head.p,hp);vrDir(f.head,0,0,-1,hf);
            hf[2]=0;
            if(std::hypot(hf[0],hf[1])<.001f)hf[0]=1;
            vnorm(hf);
            for(int k=0;k<3;k++)v.qPos[k]=hp[k]+hf[k]*.90f;
            v.qPos[2]-=.08f;
            v.qR[0]=hf[1];v.qR[1]=-hf[0];v.qR[2]=0;
            v.qU[0]=v.qU[1]=0;v.qU[2]=1;
            v.pointHand=1;v.quick=false;
            a.terminal.lastSelection=-2;
        }
        int sel=-1;
        for(int hi:{1,0}){
            VrHW& hand=v.h[hi];
            float x,y,hit[3];
            if(!hand.ok || !vrRayPlane(hand.ap,hand.aF,v.qPos,v.qR,v.qU,x,y,hit) || std::abs(x)>.35f)continue;
            if(y<.136f && y>=-.104f)sel=int((.136f-y)/.08f);
            if(y<-.135f && y>-.225f)sel=x<-.12f?4:x>.12f?3:5;
            if(sel>=0){v.pointHand=hi;break;}
        }
        if(sel>=0 && sel<3)a.upgradeSel=sel;
        const bool click=sel>=0 && (v.h[v.pointHand].trigP || R.b1P);
        if(L.menuP || R.b2P || (click && sel==3)){
            a.upgradeOpen=false;a.game.terminalEnt=-1;v.trigLock=true;
            if(a.storyVoiceHeld && a.storyVoiceId)a.mixer.holdVoice(a.storyVoiceId,false);
            a.storyVoiceHeld=false;
        }else if(click){
            if(sel>=4)changeTerminalPage(a,sel==4?-1:1);
            else {buyUpgrade(a,sel);a.terminal.lastSelection=-2;}
            vrHaptic(v.pointHand,.3f,.04f);
        }
        a.last=std::chrono::steady_clock::now();
        return true;
    }
