// One producer per long track. The callback never opens files or waits for the
// decoder. It advances consumed only after reading an entire callback buffer.
struct Feed {
    static constexpr unsigned capacity=65536;
    std::vector<int16_t> ring;
    std::atomic<uint64_t> consumed{0},published{0};
    std::atomic<bool> cancel{false},ended{false};
    std::thread worker;
    Feed(const Entry& e,bool loop,const std::string& path):ring(size_t(capacity)*e.ch){
        worker=std::thread([this,e,loop,path]{
#ifdef __ANDROID__
            void_native_worker_affinity_apply();
#endif
            try{produce(e,loop,path);}catch(...){LOG("Music stream allocation failed");}
            if(!published&&!cancel)LOG("Failed to stream %s/%s/%s",e.project,e.eventGroup,e.leaf);
            ended=true;
        });
    }
    Feed(const Feed&)=delete;
    ~Feed(){
        cancel=true;
        if(worker.joinable())worker.join();
    }
    void produce(const Entry& e,bool loop,const std::string& path){
        if(!e.size||e.size>32*1024*1024||!e.ch||e.ch>8)return;
        std::vector<uint8_t> ogg;
        {
            std::vector<uint8_t> bytes(e.size);
            auto file=std::fopen(path.c_str(),"rb");
            if(!file)return;
            bool ok=!std::fseek(file,e.offset,SEEK_SET)&&std::fread(bytes.data(),1,e.size,file)==e.size;
            std::fclose(file);
            if(!ok||cancel||!wrapVorbis(bytes,e.rate,e.ch,e.frames,e.setup,ogg))return;
        }
        uint64_t produced=0;
        do{
            if(cancel)return;
            auto decoder=openVorbis(ogg);
            if(!decoder)return;
            unsigned pos=0;
            while(!cancel&&pos<e.frames){
                uint64_t used=consumed.load(std::memory_order_acquire);
                if(produced>=used+capacity-4096){
                    std::this_thread::sleep_for(std::chrono::milliseconds(8));
                    continue;
                }
                unsigned start=unsigned(produced%capacity);
                unsigned count=std::min({4096u,capacity-start,e.frames-pos});
                int got=stb_vorbis_get_samples_short_interleaved(decoder,e.ch,
                    ring.data()+size_t(start)*e.ch,count*e.ch);
                if(got<=0)break;
                if(produced==0)LOG("Streaming %s/%s/%s %u Hz %u ch\n",e.project,e.eventGroup,e.leaf,e.rate,e.ch);
                pos+=unsigned(got);
                produced+=unsigned(got);
                published.store(produced,std::memory_order_release);
            }
            stb_vorbis_close(decoder);
            if(!pos)break;
        }while(loop&&!cancel);
    }
};
