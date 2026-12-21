#pragma once
#include <windows.h>
#include <mmsystem.h>
#include "archive.h"
#include <cstring>
#include <fstream>
#include "weapon_catalog.hpp"
namespace mods {
inline constexpr const char* names[]={"","pistol","357","smg1","ar2","shotgun","crossbow","rpg","grenade",
                                     "crowbar","physcannon","bugbait","stunstick","slam"};
class Audio {
    struct Clip {
        std::vector<uint8_t> data;
        WAVEFORMATEX fmt{};
        bool load(const Archives& arch,const std::string& path){
            int fd;uint64_t at,len;
            std::vector<uint8_t> v;
            if(!arch.locate(path,fd,at,len)||len<44||len>8*1024*1024||!arch.read(path,v)||v.size()!=len)return false;
            return decode(v);
        }
        bool decode(const std::vector<uint8_t>& v){
            if(v.size()<44||
               memcmp(v.data(),"RIFF",4)||memcmp(v.data()+8,"WAVE",4))return false;
            for(size_t p=12;p+8<=v.size();){
                unsigned size=0;memcpy(&size,&v[p+4],4);
                if(size>v.size()-p-8)return false;
                if(!memcmp(&v[p],"fmt ",4)&&size>=16)memcpy(&fmt,&v[p+8],16);
                if(!memcmp(&v[p],"data",4)&&size&&fmt.wFormatTag==1&&fmt.nChannels>=1&&fmt.nChannels<=2&&
                   fmt.nSamplesPerSec>=8000&&fmt.nSamplesPerSec<=192000&&(fmt.wBitsPerSample==8||fmt.wBitsPerSample==16)&&
                   fmt.nBlockAlign==fmt.wBitsPerSample*fmt.nChannels/8 && !(size%fmt.nBlockAlign)){
                    data.assign(v.begin()+p+8,v.begin()+p+8+size);
                    return true;
                }
                p+=8+size+(size&1);
            }
            return false;
        }
    } clips[14][2],effects[8][7],iw[iw5::size][4];
    struct Voice {
        HWAVEOUT out{};WAVEHDR hdr{};WAVEFORMATEX fmt{};
        ~Voice(){if(out){ waveOutReset(out);waveOutUnprepareHeader(out,&hdr,sizeof hdr);waveOutClose(out); }}
        bool play(Clip& clip) {
            if(out && (hdr.dwFlags&WHDR_INQUEUE)) return false;
            if(out) {
                waveOutUnprepareHeader(out,&hdr,sizeof hdr);
                if(memcmp(&fmt,&clip.fmt,sizeof fmt)) {waveOutClose(out);out=nullptr;}
            }
            fmt=clip.fmt;
            if(!out && waveOutOpen(&out,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR)return false;
            hdr={};hdr.lpData=(char*)clip.data.data();hdr.dwBufferLength=DWORD(clip.data.size());
            return waveOutPrepareHeader(out,&hdr,sizeof hdr)==0 && waveOutWrite(out,&hdr,sizeof hdr)==0;
        }
    } voices[8];
public:
    enum Cue {Eject,Grab,Insert,Pull,Release,Drop,Empty};
    bool mwPlay(int id,int event){
        if(!iw5::valid(id)||!iw5::ready||event<0||event>=4)return false;
        auto& clip=iw[id-iw5::first][event];
        if(clip.data.empty()&&!clip.decode(iw5::items[id-iw5::first].audio[event]))return false;
        for(auto& voice:voices)if(voice.play(clip))return true;
        return false;
    }
    int loadVR(const char* path="dimobox_hlvr_audio1.dat"){
        std::ifstream f(path,std::ios::binary);
        char magic[4];uint32_t count=0;
        if(!f.read(magic,4)||memcmp(magic,"HRS1",4)||!f.read((char*)&count,4)||count>49)return 0;
        Clip local[8][7];
        for(unsigned i=0;i<count;i++){
            uint32_t h[3];
            if(!f.read((char*)h,12)||!h[0]||h[0]>7||h[1]>6||h[2]<44||h[2]>(1u<<20))return 0;
            auto& dst=local[h[0]][h[1]];
            std::vector<uint8_t> v(h[2]);
            if(!dst.data.empty()||!f.read((char*)v.data(),h[2])||!dst.decode(v))return 0;
        }
        if(f.peek()!=std::char_traits<char>::eof())return 0;
        for(int i=1;i<=7;++i)for(int j=0;j<7;++j)effects[i][j]=std::move(local[i][j]);
        return int(count);
    }
    bool cue(int id,Cue event){
        if(id<=0||id>7)return false;
        auto& clip=effects[id][event].data.empty()?effects[1][event]:effects[id][event];
        if(clip.data.empty())return false;
        for(auto& voice:voices)if(voice.play(clip))return true;
        return false;
    }
    int load(){
        Archives arch;int count=0;
        if(!arch.mountExtra("pc_arch_hl2view.bin"))return 0;
        for(int i=1;i<=13;i++)for(int j=0;j<2;j++)
            count+=clips[i][j].load(arch,std::string("data/local/hl2/")+names[i]+(j?"_reload.wav":"_fire.wav"));
        return count;
    }
    void play(int id,bool reload){
        if(id<=0||id>13||clips[id][reload].data.empty())return;
        for(auto& voice:voices)if(voice.play(clips[id][reload]))break;
    }
};
}
