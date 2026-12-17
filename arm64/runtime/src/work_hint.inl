// Optional Android Performance Hint session. Load dynamically on API 26+ so
// firmware without ADPF runs the same renderer. No system settings are changed.
static int32_t main_game_tid;
extern "C" void hr_set_main_tid(int32_t tid) { main_game_tid=tid; }
struct WorkHint {
    struct Manager;
    struct Session;
    struct Api {
        Manager *(*manager)()=nullptr;
        Session *(*create)(Manager*,const int32_t*,size_t,int64_t)=nullptr;
        int (*report)(Session*,int64_t)=nullptr;
        void (*close)(Session*)=nullptr;
        Api() {
            void *lib=dlopen("libandroid.so",RTLD_NOW|RTLD_LOCAL);
            if(!lib) return;
            manager=reinterpret_cast<decltype(manager)>(dlsym(lib,"APerformanceHint_getManager"));
            create=reinterpret_cast<decltype(create)>(dlsym(lib,"APerformanceHint_createSession"));
            report=reinterpret_cast<decltype(report)>(dlsym(lib,"APerformanceHint_reportActualWorkDuration"));
            close=reinterpret_cast<decltype(close)>(dlsym(lib,"APerformanceHint_closeSession"));
        }
    };
    static Api& api(){static Api instance; return instance;}
    Session *session=nullptr;
    unsigned n=0,frames=0;
    int32_t tids[4]{};
    bool unavailable=false;

    void stop(){
        if(session) api().close(session);
        session=nullptr; n=frames=0;
    }
    ~WorkHint(){stop();}
    void add(bool game,unsigned fps,uint64_t workNs) {
        if(!game || fps<60) { if(n) stop(); return; }
        if(unavailable) return;
        auto track=[&](int32_t tid){
            if(tid<=0 || n>=4) return;
            for(unsigned i=0;i<n;++i) if(tids[i]==tid) return;
            tids[n++]=tid;
        };
        if(!session){
            track(main_game_tid);
            track(gettid());
            // The first world frames already perform substantial setup.
            // Collect the main thread and both render workers as they arrive.
            if(++frames<12 && n<3) return;
            Api &a=api();
            Manager *m=a.manager && a.create && a.report && a.close ? a.manager() : nullptr;
            // Only CPU simulation and submission are reported here. Reserve
            // the rest of the frame interval for presentation and GPU work.
            // At 120 Hz reserve time for reacquiring the shared machine
            // and GPU submission. The 90 Hz budget remains unchanged.
            const int64_t targetNs=(fps==120 ? 360000000LL : 450000000LL)/fps;
            if(m) session=a.create(m,tids,n,targetNs);
            unavailable=!session;
            void_log("[work] Android hint session %s, %u threads, target %u, CPU budget %lld us",session?"active":"unavailable",n,fps,(long long)(targetNs/1000));
            return;
        }
        // Exclude the Present wait, deliberate sleep and pauses.
        if(workNs && workNs<250000000 && api().report(session,int64_t(workNs))!=0) {
            stop();
            unavailable=true;
            void_log("[work] Android declined duration update");
        }
    }
};
