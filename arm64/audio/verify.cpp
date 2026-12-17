// Host-only test of the production decoder, event selection and render callback.
#include "engine.cpp"
#include <cassert>
#include <set>
#include <tuple>

static double render(unsigned frames) {
    std::vector<float> output(2*frames);
    mix(output.data(),frames);
    double sum=0;
    for(float sample:output){
        assert(std::isfinite(sample)&&std::abs(sample)<=1.f);
        sum+=sample*sample;
    }
    return std::sqrt(sum/output.size());
}
#include "verify_bridge.hpp"
static void checkMachine(const char* leaf,const char* soundDefinition){
    std::string path="menu_machine/machine/"+std::string(leaf);
    std::set<unsigned> variants;
    for(int i=0;i<3;i++){
        auto info=hr_audio_event(path.c_str());
        assert(info&&!std::strcmp(hr_audio_category(info),"gui"));
        unsigned mode=0;
        assert(hr_audio_property(info,14,&mode)&&(mode&24)==8);
        auto voice=hr_audio_event(path.c_str());
        assert(voice&&hr_audio_start(voice));
        auto track=find(voice);
        assert(track&&track->entry->codec==11&&track->entry->rate==44100&&track->entry->ch==1);
        assert(!std::strcmp(track->entry->project,"menu_machine"));
        assert(!std::strcmp(track->entry->group,soundDefinition));
        variants.insert(track->entry->offset);
        double rms=render(48000);
        assert(rms>0);
        std::printf("%s offset %u, RMS %.7f\n",leaf,track->entry->offset,rms);
        assert(hr_audio_command(voice,7,0,nullptr)==1);
    }
    assert(variants.size()==3);
}
static void checkMusic(){
    auto info=hr_audio_event("music/music/menu");
    assert(info&&!std::strcmp(hr_audio_category(info),"music"));
    auto id=hr_audio_event("music/music/menu");
    assert(id && hr_audio_start(id));
    auto t=find(id);
    assert(t&&t->entry->codec==15&&t->loop&&t->sample&&t->sample->ch==2&&t->sample->rate==48000);
    assert(hr_audio_command(id,10,0,nullptr)==160908);
    assert(!hr_audio_command(id,2,0,nullptr)&&render(48000)==0);
    hr_audio_tick();
    assert(!reports[MenuMusic].entry);
    assert(!hr_audio_command(id,2,1,nullptr)&&!hr_audio_command(id,11,0,nullptr));
    double begin=render(48000*3);
    assert(begin>0);
    auto& report=reports[MenuMusic];
    assert(report.entry==t->entry&&report.id==id&&report.output!=0&&!report.delivered);
    hr_audio_tick();
    assert(report.delivered);
    hr_audio_command(id,4,1,nullptr);
    assert(render(4096)==0);
    hr_audio_command(id,4,0,nullptr);
    hr_audio_command(id,11,80454,nullptr);
    double mid=render(48000);
    assert(mid>0);
    hr_audio_command(id,11,160800,nullptr);
    double wrap=render(48000*2);
    assert(wrap>0&&hr_audio_command(id,9,0,nullptr)<2000);
    std::printf("music/music/menu RMS start %.7f middle %.7f loop %.7f\n",begin,mid,wrap);
    hr_audio_command(id,1,0,nullptr);
    assert(render(512)==0);
}
static void checkStream(const char* path,const char* group,unsigned channels){
    auto& report=reports[LevelMusic];
    auto previous=report.id;
    auto id=hr_audio_event(path);
    assert(id && hr_audio_start(id));
    auto t=find(id);
    assert(t&&t->entry->ch==channels&&t->feed&&!std::strcmp(t->entry->eventGroup,group));
    auto wait=[&](){
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        while(double(t->feed->published.load())<t->frame+4097){
            assert(!t->feed->ended&&std::chrono::steady_clock::now()<deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    };
    float off[8]={};
    float left[8]={1,0,.5f,0,.5f,0,.5f,0},right[8]={0,1,0,.5f,0,.5f,0,.5f};
    wait();
    assert(hr_audio_levels(id,0,off,8)&&hr_audio_levels(id,1,off,8));
    assert(render(4096)==0);
    assert(report.id==previous);
    assert(hr_audio_levels(id,0,left,8)&&hr_audio_levels(id,1,right,8));
    double maxRms=0;
    for(int i=0;i<60;i++){
        wait();
        maxRms=std::max(maxRms,render(4096));
    }
    assert(maxRms>0);
    std::printf("stream %s %u channel(s), peak block RMS %.7f\n",path,channels,maxRms);
    hr_audio_command(id,1,0,nullptr);
    hr_audio_tick();
    assert(report.id==(previous?previous:id)&&report.peak>0&&report.output!=0&&report.delivered);
    assert(!t->feed&&render(128)==0);
}
static void checkAmbient(const char* path){
    auto& report=reports[AmbientLoop];
    auto previous=report.id;
    auto id=hr_audio_event(path);
    auto t=find(id);
    assert(t&&t->loop&&hr_audio_start(id));
    int ms=hr_audio_command(id,10,0,nullptr);
    assert(ms>500);
    assert(!hr_audio_command(id,11,ms-100,nullptr));
    double rms=render(48000);
    assert(rms>0&&hr_audio_command(id,9,0,nullptr)<1000&&hr_audio_command(id,7,0,nullptr)==25);
    std::printf("ambient %s loop RMS %.7f\n",path,rms);
    hr_audio_command(id,1,0,nullptr);
    hr_audio_tick();
    assert(report.id==(previous?previous:id)&&report.peak>0&&report.output!=0&&report.delivered);
}
bool referenceMp2(const uint8_t*,size_t,std::vector<int16_t>&,int&,int&);
static size_t checkSynthesis(const Entry& e,const Pcm& sample){
    auto f=std::fopen(location.c_str(),"rb");
    std::vector<uint8_t> bytes(e.size);
    assert(f&&!std::fseek(f,e.offset,SEEK_SET));
    assert(std::fread(bytes.data(),1,e.size,f)==e.size);
    std::fclose(f);
    std::vector<int16_t> ref;
    int ch=e.ch,rate=e.rate;
    assert(referenceMp2(bytes.data(),bytes.size(),ref,ch,rate));
    assert(ch==sample.ch&&rate==sample.rate);
    if(ref.size()>size_t(e.frames)*ch)ref.resize(size_t(e.frames)*ch);
    assert(ref==sample.s);
    return ref.size();
}

static void checkEventIndex(){
    const auto& index=eventIndex();
    size_t count=0;
    for(const auto& pair:index){
        size_t ordinal=0;
        for(const auto& e:entries)if(pair.first==e.leaf){
            assert(ordinal<pair.second.size()&&pair.second[ordinal++]==&e);
        }
        assert(ordinal==pair.second.size());
        count+=ordinal;
    }
    assert(count==sizeof(entries)/sizeof(*entries));
    std::printf("Audio event index verified %zu entries across %zu names\n",count,index.size());
}

int main(int argc,char** argv){
    checkEventIndex();
    assert(argc==2);
    hr_audio_set_game("no-audio-fixture");
    assert(!hr_audio_open());
    hr_audio_set_game(argv[1]);
    host_test::run();
    assert(hr_audio_open());
    assert(!hr_audio_event("no/such/event"));
    // Unknown, distinct legacy events should not play a guessed replacement.
    assert(!hr_audio_event("ambient/ambient/loops/muza/muza_z_wnetrza"));
    assert(!hr_audio_event("music/music/end_of_level_music"));
    assert(hr_audio_event("music/music/end_of_level"));
    assert(hr_audio_event("ambient/ambient/loops/muza/ad_sphere_3d"));
    auto id=hr_audio_event("gui/sfx/select");
    assert(id && hr_audio_start(id));
    double rms=render(2000);
    assert(rms>0);
    assert(hr_audio_command(id,7,0,nullptr)==25);
    assert(!std::strcmp(hr_audio_category(id),"gui"));
    hr_audio_pause(1);
    assert(render(4096)==0);
    hr_audio_pause(0);
    hr_audio_command(id,4,1,nullptr);
    assert(render(512)==0);
    hr_audio_command(id,4,0,nullptr);
    assert(render(512)>0);
    hr_audio_command(id,1,0,nullptr);
    assert(render(512)==0);
    auto click=hr_audio_event("GUI\\sfx\\click");
    assert(click&&hr_audio_start(click));
    double clickRms=render(4800);
    assert(clickRms>0);
    std::printf("select RMS %.7f, click RMS %.7f\n",rms,clickRms);
    hr_audio_command(click,1,0,nullptr);
    assert(render(128)==0);
    checkMachine("machine2small","/small_machine_02");
    checkMachine("machine3small","/small_machine_03");
    checkMusic();
    checkAmbient("ambient/ambient/rain-medium");
    checkAmbient("ambient/ambient/strong_wind");
    checkAmbient("ambient/ambient/ambient-hum");
    assert(!find(hr_audio_event("ambient/ambient/distant_horns"))->loop);
    checkStream("music/music/level1amb/amb1","level1amb",2);
    checkStream("music/music/level2amb/amb1","level2amb",2);
    checkStream("music/music/combat/combat1","combat",8);
    checkStream("music/music/combat/combat7-bossA","combat",6);
    std::set<unsigned> seen;
    size_t counters[16]={};
    size_t pcmCount=0;
    int bad=0,silent=0;
    for(auto& e:entries){
        if(!seen.insert(e.offset).second)continue;
        auto pcm=decode(e);
        if(!pcm){
            std::fprintf(stderr,"unreadable %s/%s codec=%d offset=%u\n",e.project,e.leaf,e.codec,e.offset);
            bad++;continue;
        }
        counters[e.codec]++;
        if(e.codec==11)pcmCount+=checkSynthesis(e,*pcm);
        if(std::none_of(pcm->s.begin(),pcm->s.end(),[](auto n){return n!=0;}))silent++;
    }
    std::printf("MP2 reference match %zu PCM samples in %zu recordings\n",pcmCount,counters[11]);
    std::printf("%zu samples, PCM16 %zu, IMA %zu, MP2 %zu, Vorbis %zu, failed %d, silent %d\n",
        seen.size(),counters[2],counters[7],counters[11],counters[15],bad,silent);
    hr_audio_shutdown();
    for(auto& report:reports)assert(!report.entry);
    assert(render(100)==0);
    return bad?1:0;
}
