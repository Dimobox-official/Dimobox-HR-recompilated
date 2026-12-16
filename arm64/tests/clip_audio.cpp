#define HR_CLIP_TEST
#include "../runtime/src/movie_audio.cpp"
#include <iostream>
#include <fstream>
#include <string>
#include <cmath>

int main() {
    std::ifstream table("clip_data.txt"), archive("../../../../pc_arch_level2.bin",std::ios::binary);
    int size,frames,rate,tracks=0;
    long long offset;
    std::string name;
    while(table>>name>>offset>>size>>frames>>rate) {
        std::vector<uint8_t> bytes(size);
        if(!archive.seekg(offset).read((char*)bytes.data(),size))return 2;
        double energy=0;
        int n=renderMovieAudio(bytes.data(),bytes.size(),rate,frames,[&](const short* pcm,int count) {
            for (int i=0;i<count;i++) energy+=double(pcm[i])*pcm[i];
            return true;
        });
        double rms=n>0?std::sqrt(energy/n/2)/32768:0;
        std::cout<<name<<" "<<n<<"/"<<frames<<" rms "<<rms<<std::endl;
        if(n<frames-4096||rms<.00001)return 3;
        ++tracks;
    }
    return tracks==14?0:4;
}
