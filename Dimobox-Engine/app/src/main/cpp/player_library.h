#pragma once
#include "archive.h"
#include "avatar_rig.h"
#include <utility>

namespace hr {
// Keep one decoded preview, independently of the clips used for gameplay.
// The list contains paths only and is built on demand from the player's archives.
struct PlayerLibrary {
    static constexpr const char* dir="data/characters/player/animations/";
    std::vector<std::string> names;
    Clip current;
    int index=-1, page=0;
    float time=0;
    void scan(const Archives& files){
        if(!names.empty())return;
        const auto start=std::strlen(dir);
        for(const auto& path:files.list(dir,".hkt"))
            if(path.size()>start+4)names.emplace_back(path.substr(start,path.size()-start-4));
    }
    int pages() const {return std::max(1,(int(names.size())+5)/6);}
    bool active() const {return index>=0;}
    void stop(){current={};time=0;index=-1;}
    static std::string group(const std::string& id){
        auto pos=id.find('/');
        if(pos!=std::string::npos)return id.substr(0,pos);
        return id.substr(0,id.find('_'));
    }
    std::string title(int row,std::string& value) const {
        int i=page*6+row;
        if(row>=6){
            value=std::to_string(page+1)+" / "+std::to_string(pages());
            return row==6?"Назад":row==8?"Дальше":active()?"Остановить":"К разделу";
        }
        if(i>=int(names.size()))return "—";
        const auto& id=names[i];
        value=(i==index?"* ":"")+group(id);
        const auto slash=id.find('/');
        std::string label=slash==std::string::npos?id:id.substr(slash+1);
        for(const char* prefix:{"bottom_","top_","full_","idle_stand_","sword_","switch_"})
            if(label.rfind(prefix,0)==0)label.erase(0,std::strlen(prefix));
        if(label.empty())label=id;
        if(group(id)=="bottom" && label=="idle")label="idle stand";
        std::replace(label.begin(),label.end(),'_',' ');
        return label;
    }
    void changePage(int button){
        if(button!=7){page=(page+(button==6?pages()-1:1))%pages();return;}
        if(names.empty())return;
        const std::string last=group(names[std::min(int(names.size())-1,page*6+5)]);
        int i=(page+1)*6;
        while(i<int(names.size()) && group(names[i])==last)++i;
        page=i>=int(names.size())?0:i/6;
    }
    bool play(const Archives& files,const Skeleton& sk,int i){
        if(i<0 || i>=int(names.size()) || sk.ref.empty())return false;
        std::vector<uint8_t> bytes;
        std::vector<Clip> clips;
        if(!files.read(dir+names[i]+".hkt",bytes) || !loadHkt(bytes,nullptr,&clips) || clips.empty())return false;
        auto& c=clips.front();
        if(c.frames<1 || c.tracks<1 || size_t(c.frames)*c.tracks!=c.data.size() ||
           !(c.frameDur>0) || !std::isfinite(c.frameDur))return false;
        for(const auto& v:c.data){
            for(float k:v.t)if(!std::isfinite(k))return false;
            for(float k:v.q)if(!std::isfinite(k))return false;
            for(float k:v.s)if(!std::isfinite(k))return false;
        }
        c.name=names[i];
        current=std::move(c);index=i;time=0;
        return true;
    }
};
}
