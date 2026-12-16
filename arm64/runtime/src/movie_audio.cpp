// Rebuild Ogg framing around the original FSB5 Vorbis packets. Stream PCM
// directly to the video player's thread instead of retaining a full soundtrack.
#include <cstdint>
#include <cstring>
#include <vector>
#include "fsb_vorbis_setup.h"
#include "../../audio/vorbis_api.inc"
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#ifndef HR_CLIP_TEST
#define STB_VORBIS_HEADER_ONLY
#include <jni.h>
#endif
#include "../../../port/pc/third_party/stb/stb_vorbis.c"
#undef C
#undef L
#undef R

namespace {
struct Pages {
    std::vector<uint8_t> data;
    uint32_t seq=0, table[256]{};
    Pages() {
        for (uint32_t i=0;i<256;i++) {
            uint32_t r=i<<24;
            for (int j=0;j<8;j++) r=(r<<1)^((r>>31)?0x04c11db7u:0);
            table[i]=r;
        }
    }
    bool append(const uint8_t* src,size_t len,uint8_t flags,uint64_t last) {
        if (!len || len>=65025 || data.size()>8*1024*1024) return false;
        size_t start=data.size(),segments=len/255+1;
        data.resize(start+27+segments+len);
        uint8_t *p=data.data()+start;
        memcpy(p,"OggS",4);
        p[5]=flags;
        memcpy(p+6,&last,8);
        memcpy(p+14,"HRAV",4);
        memcpy(p+18,&seq,4);
        ++seq;
        p[26]=uint8_t(segments);
        memset(p+27,255,segments-1);
        p[26+segments]=uint8_t(len%255);
        memcpy(p+27+segments,src,len);
        uint32_t crc=0;
        for (size_t j=start;j<data.size();j++) crc=(crc<<8)^table[(crc>>24)^data[j]];
        memcpy(p+22,&crc,4);
        return true;
    }
};

template<class Write>
int renderMovieAudio(const uint8_t* src,size_t bytes,int rate,int frames,Write write) {
    if (!src || bytes<2 || bytes>4*1024*1024 || frames<=0 || frames>10000000 ||
        (rate!=32000 && rate!=44100)) return -1;
    Pages pages;
    pages.data.reserve(bytes+256*1024);
    uint8_t id[30]={1,'v','o','r','b','i','s',0,0,0,0,2};
    memcpy(id+12,&rate,4); id[28]=0xb8; id[29]=1;
    const uint8_t comment[16]={3,'v','o','r','b','i','s',0,0,0,0,0,0,0,0,1};
    if (!pages.append(id,30,2,0) || !pages.append(comment,16,0,0)) return -2;
    if (rate==44100) {
        if (!pages.append(FSB_SETUP_6D1CDF90,sizeof FSB_SETUP_6D1CDF90,0,0)) return -2;
    } else if (!pages.append(FSB_SETUP_1BBAD506,sizeof FSB_SETUP_1BBAD506,0,0)) return -2;
    size_t off=0;
    while (off+2<=bytes) {
        size_t len=src[off]+256u*src[off+1];off+=2;
        if (!len || len>bytes-off) return -3;
        size_t end=off+len;
        bool last=end+2>bytes || (!src[end]&&!src[end+1]);
        if (!pages.append(src+off,len,last?4:0,last?uint64_t(frames):~uint64_t(0))) return -3;
        if (last) break;
        off=end;
    }
    int error=0;
    auto* stream=stb_vorbis_open_memory(pages.data.data(),int(pages.data.size()),&error,nullptr);
    if (!stream) return -100-error;
    short buf[4096];
    int total=0;
    while (total<frames) {
        int want=frames-total;
        int n=stb_vorbis_get_samples_short_interleaved(stream,2,buf,want<2048?want*2:4096);
        if (n<=0 || !write(buf,n*2)) break;
        total+=n;
    }
    stb_vorbis_close(stream);
    return total;
}
}

#ifndef HR_CLIP_TEST
extern "C" JNIEXPORT jint JNICALL Java_com_dimobox_hrrecomp_ClipSound_render(
        JNIEnv* env,jobject owner,jbyteArray input,jint rate,jint frames) {
    if (!input) return -1;
    jsize n=env->GetArrayLength(input);
    if (n<=0 || n>4*1024*1024) return -1;
    std::vector<uint8_t> bytes(n);
    env->GetByteArrayRegion(input,0,n,reinterpret_cast<jbyte*>(bytes.data()));
    if (env->ExceptionCheck()) return -1;
    jclass cls=env->GetObjectClass(owner);
    auto method=env->GetMethodID(cls,"write","([SI)Z");
    if (!method) return -1;
    jshortArray buf=env->NewShortArray(4096);
    if (!buf) return -1;
    return renderMovieAudio(bytes.data(),bytes.size(),rate,frames,[&](const short* pcm,int count) {
        env->SetShortArrayRegion(buf,0,count,pcm);
        if (env->ExceptionCheck()) return false;
        jboolean ok=env->CallBooleanMethod(owner,method,buf,count);
        return !env->ExceptionCheck() && ok==JNI_TRUE;
    });
}
#endif
