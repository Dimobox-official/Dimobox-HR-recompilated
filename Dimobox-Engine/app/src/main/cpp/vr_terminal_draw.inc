        if(a.upgradeOpen && a.terminal.lastSelection==-2){
            const bool en=a.menu.flags.lang==1;
            vrPanel(a,E,v.qPos,v.qR,v.qU,.37f,.26f,.96f);
            auto line=[&](const std::string& str,float x,float y,float h,bool sel){
                vrText(a,E,str,v.qPos,v.qR,v.qU,x,y,h,sel?1.f:.46f,sel?.83f:.92f,sel?.45f:1.f,1.f);
            };
            line(std::string(terminalPage(a.suitPage,en))+"    "+std::to_string(int(g.xp))+" XP",0,.18f,.032f,true);
            for(int i=0;i<3;i++){
                int n=(a.suitPage-1)*3+i;
                std::string name=a.suitPage?suitName(n,en):i==0?"CLN":i==1?"NRG":en?"Armor":"Броня";
                std::string state=a.suitPage?suitState(g,n,en):g.upgradeLevel[i]==Game::upgradeMax?"MAX":std::to_string(g.upgradeCost(i))+" XP";
                line(name+"    "+state,0,.082f-i*.08f,state.size()>18?.018f:.024f,i==a.upgradeSel);
            }
            if(a.time<a.upgradeNoticeUntil)line(a.upgradeNotice,0,-.125f,.018f,true);
            line(en?"< Back":"< Назад",-.235f,-.19f,.025f,false);
            line(en?"Next >":"Далее >",0,-.19f,.025f,false);
            line(en?"Exit":"Выход",.235f,-.19f,.025f,false);
            auto& hand=v.h[v.pointHand];float x,y,hit[3];
            if(hand.ok && vrRayPlane(hand.ap,hand.aF,v.qPos,v.qR,v.qU,x,y,hit)){
                vrBeam(E,hand.ap,hit,.003f,.3f,.9f,1,.65f);
                vrDot(E,hit,.009f,.7f,1,1,1,false);
            }
        }
