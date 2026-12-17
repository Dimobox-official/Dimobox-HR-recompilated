// Event playback for the local AArch64 port. No FMOD SDK or Windows DLLs.
#include "mp2.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <mutex>
#include <cctype>
#include <memory>
#include <map>
#include <unordered_map>
#include <string>
#include <future>
#include <thread>
#include <chrono>
#include "menu_vorbis.hpp"
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#include <android/log.h>
extern "C" int void_native_worker_affinity_apply(void);
#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"HRaudio",__VA_ARGS__)
#else
#define LOG(...) std::fprintf(stderr,__VA_ARGS__)
#endif

namespace {
struct Entry {
    const char *project,*leaf,*group,*category;
    float gain;
    unsigned offset,size,codec,rate,ch,frames,mode;
    float distance;
    unsigned setup;
    const char* eventGroup;
    unsigned playMode;
    bool isMenu()const{return codec==15&&!strcmp(leaf,"menu")&&!strcmp(project,"music");}
    bool streaming()const{return codec==15&&!isMenu()&&(ch>2||frames>rate*10u);}
};
const Entry entries[]={
#include "events.inc"
};
// Preserve catalogue order within each name. Variant selection uses this
// order even when two projects have a sample with the same leaf.
using EventIndex=std::unordered_map<std::string,std::vector<const Entry*>>;
const EventIndex& eventIndex(){
    static const EventIndex index=[]{
        EventIndex byName;
        byName.reserve(sizeof(entries)/sizeof(*entries));
        for(const auto& e:entries)byName[e.leaf].push_back(&e);
        return byName;
    }();
    return index;
}
struct Pcm {
    std::vector<int16_t> s;
    int rate=0,ch=0;
};
uint16_t rd16(const uint8_t* d){return d[0]|(d[1]<<8);}
#include "ima.inc"
std::string location;
std::map<unsigned,std::weak_ptr<Pcm>> cache;
std::shared_ptr<Pcm> recent[32];
unsigned ring=0;
// Strong references for long billboard clips, most recently used first.
// The control mutex protects these and the offset lookup. Tracks keep their
// own reference, so evicting an entry cannot interrupt playback.
std::array<std::shared_ptr<Pcm>,8> recentAds;
unsigned adReports=0;
void retainAd(const std::shared_ptr<Pcm>& p){
    size_t remaining=8u*1024*1024;
    if(p->s.capacity()>remaining/sizeof(int16_t))return;
    auto it=std::find(recentAds.begin(),recentAds.end(),p);
    if(it==recentAds.end()){
        it=recentAds.end()-1;
        *it=p;
    }
    std::rotate(recentAds.begin(),it,it+1);
    for(auto& slot:recentAds){
        if(!slot)break;
        size_t bytes=slot->s.capacity()*sizeof(int16_t);
        if(bytes>remaining){
            // Evict the whole older suffix to keep the live prefix contiguous.
            remaining=0;
            slot.reset();
        }
        else remaining-=bytes;
    }
}
bool ready=false;
std::shared_future<std::shared_ptr<Pcm>> menu;
std::shared_ptr<Pcm> readSample(const Entry &e,const std::string& path){
    if(!e.size||e.size>32*1024*1024||e.frames>48000*360||!e.ch||e.ch>8)return {};
    auto file=std::fopen(path.c_str(),"rb");
    if(!file)return {};
    std::vector<uint8_t> bytes(e.size);
    bool ok=!std::fseek(file,e.offset,SEEK_SET)&&std::fread(bytes.data(),1,e.size,file)==e.size;
    std::fclose(file);
    if(!ok)return {};
    auto p=std::make_shared<Pcm>();
    p->ch=e.ch;p->rate=e.rate;
    if(e.codec==15){
        if(!decodeVorbis(bytes,e.rate,e.ch,e.frames,e.setup,p->s)){
            LOG("%s/%s Vorbis decode failed\n",e.project,e.leaf);return {};
        }
        if(e.isMenu())LOG("music/music/menu decoded %zu stereo frames at %d Hz\n",p->s.size()/2,p->rate);
    }else if(e.codec==11){
        if(!decodeMp2(bytes.data(),bytes.size(),p->s,p->ch,p->rate))return {};
    }else if(e.codec==7)decodeIma(bytes.data(),bytes.size(),p->ch,*p);
    else if(e.codec==2){p->s.resize(e.size/2);std::memcpy(p->s.data(),bytes.data(),p->s.size()*2);}
    else return {};
    if(p->ch<1||p->ch>8||p->rate<4000||p->rate>96000||p->s.empty())return {};
    if(p->s.size()>size_t(e.frames)*p->ch)p->s.resize(size_t(e.frames)*p->ch);
    return p;
}
std::shared_ptr<Pcm> decode(const Entry &e,bool* cacheHit=nullptr){
    auto p=cache[e.offset].lock();
    if(cacheHit)*cacheHit=bool(p);
    if(!p){
        if(e.isMenu()&&menu.valid())p=menu.get();
        else{
#ifdef __ANDROID__
            const auto start=std::chrono::steady_clock::now();
#endif
            p=readSample(e,location);
#ifdef __ANDROID__
            const auto us=std::chrono::duration_cast<std::chrono::microseconds>(
                std::chrono::steady_clock::now()-start).count();
            if(us>=5000)LOG("sync decode %s/%s codec=%u us=%lld ok=%d\n",
                e.project,e.leaf,e.codec,(long long)us,int(bool(p)));
#endif
        }
        if(!p)return {};
        cache[e.offset]=p;
        if(p->s.size()<512000)recent[ring++%32]=p;
    }
    if(e.codec==11&&p->s.size()>=512000&&!std::strncmp(e.leaf,"ad_",3))retainAd(p);
    return p;
}
#include "feed.inc"
// One report for the menu and two for gameplay per open/shutdown cycle.
// Access is covered by state. The callback only writes POD data.
enum MixKind { MenuMusic, AmbientLoop, LevelMusic, MixKindCount };
struct MixReport {
    const Entry* entry=nullptr;
    unsigned id=0;
    int channelIndex=0;
    float peak=0,output=0;
    bool delivered=false;
};
MixReport reports[MixKindCount];
struct Track {
    const Entry* entry=nullptr;
    unsigned id=0;
    MixKind monitor=MixKindCount;
    bool running=false,paused=false,loop=false,spatial=false;
    float position[3]={},volume=1,pitch=1,occlusion=0;
    double frame=0;
    std::shared_ptr<Pcm> sample;
    std::shared_ptr<Feed> feed;
    float levels[2][8]={{1,0,.5f,0,.5f,0,.5f,0},{0,1,0,.5f,0,.5f,0,.5f}};
};
std::mutex state;
std::mutex control;
Track tracks[128];
float ear[3]={},right[3]={1,0,0};
unsigned serial=0;
int rate=48000;
bool suspended=false;
void mix(float* out,int frames){
    std::memset(out,0,sizeof(float)*frames*2);
    std::unique_lock<std::mutex> lk(state,std::try_to_lock);
    if(!lk.owns_lock()||suspended)return;
    MixReport block[MixKindCount];
    for(auto& t:tracks){
        if(!t.running||t.paused||(!t.sample&&!t.feed))continue;
        float gain=t.volume*std::min(t.entry->gain,2.f)*(1.f-.9f*t.occlusion);
        float pan=0;
        if(t.spatial){
            float d=0;
            for(int i=0;i<3;i++){float x=t.position[i]-ear[i];d+=x*x;pan+=right[i]*x;}
            d=std::sqrt(d);
            gain/=1.f+.08f*d;
            pan=std::clamp(pan/std::max(1.f,d),-1.f,1.f);
        }
        float l=gain*std::min(1.f,1.f-pan)/32768.f,r=gain*std::min(1.f,1.f+pan)/32768.f;
        auto* probe=t.monitor!=MixKindCount&&!reports[t.monitor].entry?&block[t.monitor]:nullptr;
        auto add=[&](int i,float x,float y){
            out[2*i]+=x;out[2*i+1]+=y;
            if(!probe)return;
            float a=std::abs(x),b=std::abs(y),peak=std::max(a,b);
            if(peak>probe->peak){
                probe->peak=peak;probe->channelIndex=2*i+(b>a);
                probe->entry=t.entry;probe->id=t.id;
            }
        };
        if(t.feed){
            Feed& stream=*t.feed;
            const auto& entry=*t.entry;
            const auto written=stream.published.load(std::memory_order_acquire);
            const double step=double(entry.rate)*t.pitch/rate;
            for(int i=0;i<frames;++i){
                uint64_t frame=uint64_t(t.frame);
                if(frame+1>=written){
                    if(stream.ended)t.running=false;
                    break;
                }
                float fraction=float(t.frame-frame);
                auto a=stream.ring.data()+size_t(frame%Feed::capacity)*entry.ch;
                auto b=stream.ring.data()+size_t((frame+1)%Feed::capacity)*entry.ch;
                float left=0,rightValue=0;
                for(unsigned channel=0;channel<entry.ch;++channel){
                    float val=a[channel]+fraction*(b[channel]-a[channel]);
                    left+=val*t.levels[0][channel];rightValue+=val*t.levels[1][channel];
                }
                add(i,l*left,r*(entry.ch==1?left:rightValue));
                t.frame+=step;
            }
            stream.consumed.store(uint64_t(t.frame),std::memory_order_release);
            continue;
        }
        auto& p=*t.sample;
        size_t count=p.s.size()/p.ch;
        double step=double(p.rate)*t.pitch/rate;
        for(int i=0;i<frames;i++){
            if(t.frame>=count){
                if(!t.loop||!count){t.running=false;break;}
                t.frame=std::fmod(t.frame,double(count));
            }
            size_t k=size_t(t.frame);
            float f=float(t.frame-k);
            size_t n=(k+1<count?k+1:(t.loop?0:k))*p.ch;
            k*=p.ch;
            float x=l*(p.s[k]+f*(p.s[n]-p.s[k]));
            k+=p.ch-1;n+=p.ch-1;
            add(i,x,r*(p.s[k]+f*(p.s[n]-p.s[k])));
            t.frame+=step;
        }
    }
    for(int i=0;i<2*frames;i++)out[i]=std::tanh(out[i]);
    for(int k=0;k<MixKindCount;++k){
        auto& m=block[k];
        if(!m.entry||m.peak<1.f/32768.f||!std::isfinite(m.peak))continue;
        m.output=out[m.channelIndex];
        if(std::isfinite(m.output)&&m.output!=0)reports[k]=m;
    }
}
#ifdef __ANDROID__
AAudioStream* stream=nullptr;
std::atomic<bool> disconnected{false};
void closeStream(){
    if(stream){AAudioStream_requestStop(stream);AAudioStream_close(stream);stream=nullptr;}
}
bool openStream(){
    if(stream)return true;
    AAudioStreamBuilder *b=nullptr;
    if(AAudio_createStreamBuilder(&b)!=AAUDIO_OK)return false;
    AAudioStreamBuilder_setFormat(b,AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setChannelCount(b,2);
    AAudioStreamBuilder_setSharingMode(b,AAUDIO_SHARING_MODE_SHARED);
    AAudioStreamBuilder_setPerformanceMode(b,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
    AAudioStreamBuilder_setDataCallback(b,[](AAudioStream*,void*,void* dst,int32_t frames)->aaudio_data_callback_result_t{
        mix(static_cast<float*>(dst),frames);return AAUDIO_CALLBACK_RESULT_CONTINUE;},nullptr);
    AAudioStreamBuilder_setErrorCallback(b,[](AAudioStream*,void*,aaudio_result_t){disconnected.store(true);},nullptr);
    auto result=AAudioStreamBuilder_openStream(b,&stream);
    AAudioStreamBuilder_delete(b);
    if(result!=AAUDIO_OK||!stream){stream=nullptr;LOG("AAudio open %d",result);return false;}
    rate=AAudioStream_getSampleRate(stream);
    if(rate<=0||AAudioStream_getChannelCount(stream)!=2||AAudioStream_getFormat(stream)!=AAUDIO_FORMAT_PCM_FLOAT||
        AAudioStream_requestStart(stream)!=AAUDIO_OK){closeStream();return false;}
    LOG("AAudio %d Hz, %zu variants",rate,sizeof(entries)/sizeof(*entries));
    return true;
}
#else
void closeStream(){}
bool openStream(){return true;}
#endif
std::string clean(const char* path){
    std::string s(path?path:"");
    for(auto& c:s)c=c=='\\'?'/':char(std::tolower((unsigned char)c));
    return s;
}
unsigned cursor=0;
Track* find(unsigned id){
    auto &t=tracks[id%128];
    return t.entry&&t.id==id?&t:nullptr;
}
}
extern "C" void hr_audio_set_game(const char* root){
    std::lock_guard<std::mutex> guard(control);
    location=std::string(root?root:".")+"/pc_arch_level2.bin";
}
extern "C" int hr_audio_open(){
    std::lock_guard<std::mutex> guard(control);
    FILE* file=std::fopen(location.c_str(),"rb");
    if(!file){LOG("No pc_arch_level2.bin");return 0;}
    std::fclose(file);
    ready=openStream();
    if(ready&&!menu.valid()){
        for(const auto& entry:entries)if(entry.isMenu()){
            // Preload outside the mixer callback while the game starts.
            try{
                menu=std::async(std::launch::async,[entry,path=location]{
#ifdef __ANDROID__
                    void_native_worker_affinity_apply();
#endif
                    try{return readSample(entry,path);}catch(...){return std::shared_ptr<Pcm>{};}
                }).share();
            }catch(...){LOG("Music preload unavailable, using synchronous decode");}
            break;
        }
    }
    return ready;
}
extern "C" void hr_audio_shutdown(){
    std::lock_guard<std::mutex> guard(control);
    closeStream();
    menu={};
    std::lock_guard<std::mutex> lk(state);
    for(auto& t:tracks)t={};
    for(auto& report:reports)report={};
    for(auto& p:recent)p.reset();
    for(auto& p:recentAds)p.reset();
    adReports=0;
    cache.clear();
    ready=false;
}
extern "C" void hr_audio_pause(int paused){
    std::lock_guard<std::mutex> guard(control);
    {std::lock_guard<std::mutex> lk(state);suspended=paused!=0;}
#ifdef __ANDROID__
    if(stream){
        if(paused)AAudioStream_requestPause(stream);
        else if(AAudioStream_requestStart(stream)!=AAUDIO_OK)disconnected.store(true);
    }
#endif
}
extern "C" void hr_audio_tick(){
    // Drop completed streams off the callback thread and outside the mixer lock.
    std::shared_ptr<Feed> done;
    MixReport pending[MixKindCount];
    {
        std::lock_guard<std::mutex> lk(state);
        for(auto& t:tracks)if(!t.running&&t.feed){done=std::move(t.feed);break;}
        for(int k=0;k<MixKindCount;++k)if(reports[k].entry&&!reports[k].delivered){
            pending[k]=reports[k];reports[k].delivered=true;
        }
    }
    for(const auto& m:pending)if(m.entry){
        const auto& e=*m.entry;
        LOG("mixed %s/%s/%s id=%08x peak=%.8g output=%.8g\n",e.project,
            *e.eventGroup?e.eventGroup:e.project,e.leaf,m.id,m.peak,m.output);
    }
#ifdef __ANDROID__
    if(disconnected.exchange(false)){
        std::lock_guard<std::mutex> guard(control);
        if(ready){closeStream();ready=openStream();}
    }
#endif
}
extern "C" unsigned hr_audio_event(const char* path){
    auto s=clean(path);
    auto sep=s.rfind('/');
    std::string leaf=sep==s.npos?s:s.substr(sep+1);
    std::vector<const Entry*> matches;
    int best=-1;
    const auto& index=eventIndex();
    const auto named=index.find(leaf);
    if(named==index.end())return 0;
    for(const Entry* candidate:named->second){
        const auto& e=*candidate;
        std::string project=std::string(e.project)+"/";
        int score=s.find(project)!=s.npos?4:0;
        if(s.find(e.group)!=s.npos)score+=2;
        if(*e.eventGroup&&s.find("/"+std::string(e.eventGroup)+"/")!=s.npos)score+=8;
        if(score>best){matches.clear();best=score;}
        if(score==best)matches.push_back(&e);
    }
    if(matches.empty())return 0;
    if(!best&&strcmp(matches.front()->project,matches.back()->project))return 0;
    std::lock_guard<std::mutex> lk(state);
    for(unsigned i=0;i<128;i++){
        unsigned id=0x50000000u+(++serial & 0x0fffffffu);
        auto& t=tracks[id%128];
        if(t.running)continue;
        t={};t.id=id;t.entry=matches[cursor++%matches.size()];
        t.loop=t.entry->playMode==0;
        if(t.entry->isMenu())t.monitor=MenuMusic;
        else if(t.loop&&!strcmp(t.entry->project,"ambient"))t.monitor=AmbientLoop;
        else if(!strcmp(t.entry->project,"music")&&strcmp(t.entry->eventGroup,"music"))t.monitor=LevelMusic;
        return id;
    }
    return 0;
}
extern "C" void hr_audio_listener(const float* pos,const float* fwd,const float* up){
    std::lock_guard<std::mutex> lk(state);
    if(pos)std::copy(pos,pos+3,ear);
    if(fwd&&up)for(int i=0;i<3;i++)right[i]=fwd[(i+1)%3]*up[(i+2)%3]-fwd[(i+2)%3]*up[(i+1)%3];
}
extern "C" int hr_audio_start(unsigned id){
    std::lock_guard<std::mutex> guard(control);
    if(!ready)return 0;
    const Entry* e=nullptr;
    {std::lock_guard<std::mutex> lk(state);if(auto t=find(id))e=t->entry;}
    if(!e)return 0;
    std::shared_ptr<Feed> feed;
    std::shared_ptr<Pcm> p;
    bool cacheHit=false;
    if(e->streaming()){
        bool loop=false;
        {std::lock_guard<std::mutex> lk(state);if(auto t=find(id))loop=t->loop;else return 0;}
        try{feed=std::make_shared<Feed>(*e,loop,location);}catch(...){return 0;}
    }else{
        p=decode(*e,&cacheHit);
        if(!p)return 0;
    }
    std::unique_lock<std::mutex> lk(state);
    auto t=find(id);
    if(!t)return 0;
    if(e->isMenu()){
        for(auto& prev:tracks)if(prev.entry==e&&prev.running&&prev.id!=id)prev.running=false;
        LOG("music/music/menu started volume=%.3f paused=%d\n",t->volume*e->gain,int(t->paused));
    }
    t->feed.swap(feed);t->sample=p;t->frame=0;t->running=true;
    lk.unlock();
    if(adReports<24&&!std::strncmp(e->leaf,"ad_",3)){
        ++adReports;
        LOG("ad start %s/%s id=%08x hit=%d\n",e->project,e->leaf,id,int(cacheHit));
    }
    return 1;
}
extern "C" int hr_audio_command(unsigned id,int command,float f,const float* v){
    std::lock_guard<std::mutex> lk(state);
    auto t=find(id);
    if(!t||!std::isfinite(f))return -1;
    switch(command){
    case 1:t->running=false;t->sample.reset();if(t->feed)t->feed->cancel=true;break;
    case 2:t->volume=std::clamp(f,0.f,4.f);break;
    case 3:t->pitch=std::clamp(f,.25f,4.f);break;
    case 4:t->paused=f!=0;break;
    case 5:if(v){std::copy(v,v+3,t->position);t->spatial=(t->entry->mode&16)!=0;}break;
    case 6:t->occlusion=std::clamp(f,0.f,1.f);break;
    case 7:return t->running?25:1;
    case 8:return t->paused;
    case 9:return int(std::fmod(t->frame,double(t->entry->frames))*1000/(t->sample?t->sample->rate:t->entry->rate));
    case 10:return int(double(t->entry->frames)*1000/t->entry->rate);
    case 11:{
        double frame=std::max(0.f,f)*.001*(t->sample?t->sample->rate:t->entry->rate);
        if(frame>t->entry->frames||(t->feed&&frame<t->frame))return -1;
        t->frame=frame;
        if(t->feed)t->feed->consumed.store(uint64_t(frame),std::memory_order_release);
        break;
    }
    default:return -1;
    }
    return 0;
}
extern "C" int hr_audio_levels(unsigned id,unsigned speaker,const float* levels,unsigned count){
    if(speaker>=2||!count||count>8||!levels)return 0;
    std::lock_guard<std::mutex> lk(state);
    auto t=find(id);
    if(!t||!t->feed)return 0;
    for(unsigned i=0;i<count;++i)if(!std::isfinite(levels[i]))return 0;
    for(unsigned i=0;i<8;++i)t->levels[speaker][i]=i<count?std::clamp(levels[i],-2.f,2.f):0.f;
    return 1;
}
extern "C" const char* hr_audio_category(unsigned id){
    std::lock_guard<std::mutex> lk(state);
    auto t=find(id);
    return t?t->entry->category:nullptr;
}
extern "C" int hr_audio_property(unsigned id,unsigned index,unsigned* bits){
    std::lock_guard<std::mutex> lk(state);
    auto t=find(id);
    if(!t)return 0;
    float value=0;
    switch(index){
    case 3:break;
    case 14:*bits=t->entry->mode;return 1;
    case 18:value=t->entry->distance;break;
    case 20:case 21:value=360;break;
    case 22:value=1;break;
    default:return 0;
    }
    memcpy(bits,&value,4);return 1;
}
