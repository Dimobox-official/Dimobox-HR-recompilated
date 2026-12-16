// Metadata comes from music.fev and FSB5. Rebuild the Ogg framing expected by
// the local stb decoder, as in port/pc/music_pc.cpp (dimobox).
#pragma once
#include "fsb_vorbis_setup.h"
#include "vorbis_api.inc"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "../../port/pc/third_party/stb/stb_vorbis.c"
#undef L
#undef R
#undef C

namespace {
bool wrapVorbis(const std::vector<uint8_t>& bytes,int rate,int channels,
                unsigned frames,unsigned crcId,std::vector<uint8_t>& ogg){
    if(rate<4000||rate>96000||channels<1||channels>8||!frames||frames>48000u*360)return false;
    const FsbVorbisSetup* setup=nullptr;
    for(auto& row:FSB_VORBIS_SETUPS)if(row.crc==crcId){setup=&row;break;}
    if(!setup)return false;
    uint32_t table[256];
    for(uint32_t i=0;i<256;++i){
        uint32_t x=i<<24;
        for(int j=0;j<8;++j)x=(x&0x80000000u)?(x<<1)^0x04c11db7u:x<<1;
        table[i]=x;
    }
    ogg.clear();
    ogg.reserve(bytes.size()+512*1024);
    uint32_t seq=0;
    auto packet=[&](const uint8_t* data,size_t n,uint8_t flags,uint64_t granule){
        if(!n||n>=255*255)return false;
        size_t start=ogg.size(),segments=n/255+1;
        ogg.resize(start+27+segments+n);
        auto dst=ogg.data()+start;
        memcpy(dst,"OggS",4);
        dst[5]=flags;
        memcpy(dst+6,&granule,8);
        memcpy(dst+14,"HRMU",4);
        memcpy(dst+18,&seq,4);
        ++seq;
        dst[26]=uint8_t(segments);
        memset(dst+27,255,segments-1);
        dst[26+segments]=uint8_t(n%255);
        memcpy(dst+27+segments,data,n);
        uint32_t crc=0;
        for(size_t i=start;i<ogg.size();++i)crc=(crc<<8)^table[(crc>>24)^ogg[i]];
        memcpy(dst+22,&crc,4);
        return true;
    };
    uint8_t identification[30]={1,'v','o','r','b','i','s'};
    identification[11]=uint8_t(channels);
    memcpy(identification+12,&rate,4);
    identification[28]=0xb8;identification[29]=1;
    const uint8_t comment[16]={3,'v','o','r','b','i','s',0,0,0,0,0,0,0,0,1};
    if(!packet(identification,sizeof identification,2,0)||
       !packet(comment,sizeof comment,0,0)||
       !packet(setup->data,setup->size,0,0))return false;
    size_t off=0;
    while(off+2<=bytes.size()){
        size_t n=bytes[off]+256u*bytes[off+1];
        off+=2;
        if(!n)break;
        if(n>bytes.size()-off)return false;
        size_t end=off+n;
        bool last=end+2>bytes.size()||(!bytes[end]&&!bytes[end+1]);
        if(!packet(bytes.data()+off,n,last?4:0,last?uint64_t(frames):~uint64_t(0)))return false;
        off=end;
        if(last)break;
    }
    return seq>3;
}
stb_vorbis* openVorbis(const std::vector<uint8_t>& ogg){
    static std::mutex lock;
    std::lock_guard<std::mutex> guard(lock);
    int error=0;
    return stb_vorbis_open_memory(ogg.data(),int(ogg.size()),&error,nullptr);
}
bool decodeVorbis(const std::vector<uint8_t>& bytes,int rate,int channels,
                  unsigned frames,unsigned crcId,std::vector<int16_t>& pcm){
    std::vector<uint8_t> ogg;
    if(!wrapVorbis(bytes,rate,channels,frames,crcId,ogg))return false;
    auto decoder=openVorbis(ogg);
    if(!decoder)return false;
    pcm.resize(size_t(frames)*channels);
    int got=stb_vorbis_get_samples_short_interleaved(decoder,channels,pcm.data(),int(pcm.size()));
    stb_vorbis_close(decoder);
    if(got<=0||unsigned(got)+4096u<frames){pcm.clear();return false;}
    pcm.resize(size_t(got)*channels);
    return true;
}
}
