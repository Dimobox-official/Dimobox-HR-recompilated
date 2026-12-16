#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
struct Child { uint8_t *streamShadow=nullptr; uint32_t streamBytes=0; };
#include "stream.inl"

int main() {
    std::mt19937 rnd(0x7365u);
    unsigned tests=0;
    for (unsigned n : {1u,7u,16u,511u,512u,513u,2048u,65535u,65536u,65537u,2097152u}) {
        std::vector<uint8_t> initial(n),guest(n),out(n+2);
        for (auto &v:initial) v=uint8_t(rnd());
        Child c;
        assert(stream_prepare(&c,n,initial.data()));
        assert(!memcmp(c.streamShadow,initial.data(),n));
        for (unsigned k=0;k<32;++k) {
            std::fill(out.begin(),out.end(),0xA7u);
            assert(stream_prepare(&c,n,nullptr));
            guest=initial;
            if (k==1) for (auto &v:guest) v^=0x5Au;
            if (k==2) for (size_t i=0;i<n;i+=2) guest[i]^=0x41u;
            if (k==3) { guest.front()^=0x98u; guest.back()^=0x17u; }
            if (k>3) for (unsigned j=0;j<20;++j) {
                unsigned x=rnd()%n, end=std::min(n,x+unsigned(rnd()%1500));
                for (;x<end;++x) guest[x]=uint8_t(rnd());
            }
            unsigned touched=stream_commit(out.data()+1,guest.data(),c.streamShadow,n);
            assert(out.front()==0xA7 && out.back()==0xA7);
            unsigned changes=0;
            for (unsigned i=0;i<n;++i) {
                bool write=initial[i]!=guest[i];
                changes+=write;
                assert(out[i+1]==(write?guest[i]:0xA7));
            }
            assert(changes==touched && !memcmp(c.streamShadow,guest.data(),n));
            initial=guest;
            ++tests;
        }
        stream_forget(&c); stream_forget(&c);
        assert(stream_resident==0 && !c.streamShadow);
    }
    Child a,b,c,d;
    std::vector<uint8_t> full(16*1024*1024);
    assert(!stream_prepare(&a,full.size()+1,nullptr));
    assert(stream_prepare(&a,full.size(),full.data()));
    assert(stream_prepare(&b,full.size(),full.data()));
    assert(stream_prepare(&c,full.size(),full.data()));
    assert(stream_resident==48u*1024u*1024u);
    assert(!stream_prepare(&d,1,nullptr));
    stream_forget(&a); stream_forget(&b); stream_forget(&c);
    assert(!stream_resident);
    printf("%u exact-write and shadow checks, allocation bounds verified\n",tests);
}
