#pragma once
#include <string>
#include <vector>
#include <sstream>
struct ExtraWeapon {
    int model=0,key=0,capacity=0;
    std::wstring tag,title;
    float mark[3]{};
    std::vector<unsigned char> audio[4];
};
namespace iw5 {
inline constexpr int first=32, size=25, end=first+size, perPage=8;
inline bool ready=false;
inline bool valid(int id){return id>=first && id<end;}
inline int start(int page){return page>0 ? first+(page-1)*perPage : 0;}
inline int page(int id){return valid(id)?(id>=first+16?3:1+(id-first)/perPage):0;}
inline int amount(int page){return page==3?size-16:perPage;}
inline ExtraWeapon items[size]={
    {3,0,30,L"M4A1",L"M4A1"},
    {3,0,30,L"AK47",L"AK47"},
    {3,0,30,L"ACR",L"ACR"},
    {3,0,30,L"G36C",L"G36C"},
    {3,0,30,L"M16A4",L"M16A4"},
    {3,0,30,L"SCAR-L",L"SCAR-L"},
    {3,0,20,L"MK14",L"MK14"},
    {3,0,30,L"Type95",L"Type95"},
    {3,0,30,L"CM901",L"CM901"},
    {3,0,30,L"MP5",L"MP5"},
    {3,0,32,L"UMP45",L"UMP45"},
    {3,0,50,L"P90",L"P90"},
    {3,0,36,L"PP90",L"PP90"},
    {1,0,8,L"DEagle",L"DEagle"},
    {1,0,12,L"USP45",L"USP45"},
    {1,0,12,L"P99",L"P99"},
    {1,0,20,L"G18",L"G18"},
    {1,0,32,L"MP9",L"MP9"},
    {3,0,8,L"AA12",L"AA12"},
    {3,0,10,L"SVD",L"SVD"},
    {3,0,5,L"MSR",L"MSR"},
    {3,0,20,L"RSASS",L"RSASS"},
    {3,0,5,L"AS50",L"AS50"},
    {3,0,100,L"MG36",L"MG36"},
    {3,0,1,L"M203",L"M4 + M203"}
};
}
struct WeaponCatalog {
    static constexpr int builtin=14,limit=20;
    static constexpr int physgun=21;
    bool physics=false;
    int sectors() const { return count()+int(physics); }
    int sector(int id) const {return physics && id==physgun ? count() : id;}
    int weapon(int index) const {return physics && index==count()?physgun:index;}
    std::vector<ExtraWeapon> extra;
    int count() const { return builtin+int(extra.size()); }
    const ExtraWeapon* get(int id) const {
        static const ExtraWeapon phys{10,'P',0,L"PHYS",L"GMod Physgun"};
        if(id==physgun && physics)return &phys;
        if(iw5::valid(id))return &iw5::items[id-iw5::first];
        return id>=builtin && id<count()?&extra[id-builtin]:nullptr;
    }
    int model(int id) const {
        if(auto p=get(id))return p->model;
        return id>0 && id<builtin?id:0;
    }
    // Registered at startup by the optional local scripts. Commit only a
    // complete list, so an interrupted write cannot shift an existing ID.
    bool extend(std::istream& source) {
        std::string line;
        std::vector<ExtraWeapon> candidate;
        while(std::getline(source,line)){
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            if(line.empty())continue;
            if(line.size()>96 || candidate.size()>=limit-builtin)return false;
            std::istringstream s(line);
            ExtraWeapon item;
            std::string tag,title;
            if(!(s>>item.model>>item.key>>item.capacity>>tag) || s.get()!=' ' ||
               !std::getline(s,title) || item.model<1 || item.model>7 || item.key<1 || item.key>254 ||
               item.capacity<1 || item.capacity>9999 || tag.size()>6 || title.size()>32 ||
               tag.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=tag.npos)return false;
            for(unsigned char c:title)if(c<32 || c>126)return false;
            item.title.assign(title.begin(),title.end());
            item.tag.assign(tag.begin(),tag.end());
            candidate.push_back(item);
        }
        if(candidate.size()<=extra.size() || !source.eof())return false;
        extra.swap(candidate);
        return true;
    }
};
