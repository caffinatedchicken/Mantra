// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <fstream>
#include <sstream>
#include <iostream>
#include "../src/book_index.h"
#include "../src/book_voice.h"
using std::string;
static string be(uint64_t value,int n){
    string bytes(n,0);
    while(n){bytes[--n]=char(value);value>>=8;}
    return bytes;
}
static string box(string type,string data){
    return be(8+data.size(),4)+type+data;
}
static book_index::Index parse(string data){
    std::istringstream input(data);
    return book_index::parse(input,data.size());
}
int main(int argc,char **argv){
    for(int version=0;version<=1;version++){
        auto movie=box("mvhd",be(version,1)+string(version?19:11,0)+be(1000,4)+be(7210500,version?8:4));
        auto chapters=box("chpl",be(1,1)+string(7,0)+be(2,1)+be(0,8)+be(1,1)+"A"+be(600000000,8)+be(1,1)+"B");
        auto data=box("mdat","test")+box("moov",movie+box("udta",chapters));
        auto index=parse(data);
        assert(index.seconds==7211 && index.count==2 && index.chapter[1]==60);
        for(unsigned n=0;n<data.size();n++)assert(!parse(data.substr(0,n)).seconds);
        assert(!parse(box("moov",movie+be(1,4)+"udta"+be(UINT64_MAX,8))).seconds);
        assert(!parse(box("moov",box("mvhd",string(32,0)))).seconds);
        auto bad=box("chpl",be(1,1)+string(7,0)+be(1,1)+be(0,8)+be(255,1));
        assert(parse(box("moov",movie+box("udta",bad))).count==0);
    }
    assert(book_target(-3,30)==0 && book_target(100000,100000)==99999 && book_target(37,80)==37);
    EqStage voice{},music{};
    auto clear=voice_curve(voice_presets[1]);
    eq_configure(&voice,&clear,48000);
    auto flat=voice_curve(voice_presets[0]);
    eq_configure(&music,&flat,48000);
    assert(eq_response_db(&voice,2000,48000)-eq_response_db(&voice,250,48000)>5);
    int16_t pcm[1024],copy[1024];
    for(int i=0;i<1024;i++)pcm[i]=int16_t(i*139);
    memcpy(copy,pcm,sizeof(pcm));
    eq_process(&music,(uint8_t*)pcm,512,2,2,16);
    assert(!memcmp(copy,pcm,sizeof(pcm)));
    eq_process(&voice,(uint8_t*)pcm,512,2,2,16);
    assert(memcmp(copy,pcm,sizeof(pcm)) && !eq_processing(&music));
    for(auto preset:voice_presets){
        auto s=voice_curve(preset);assert(eq_valid(&s));
        eq_configure(&voice,&s,48000);
        for(double f=20;f<22000;f*=1.02)assert(eq_response_db(&voice,f,48000)<0.001);
    }
    if(argc>1){
        std::ifstream in(argv[1],std::ios::binary|std::ios::ate);
        auto result=book_index::parse(in,in.tellg());
        std::cout<<result.seconds<<" seconds, "<<result.count<<" chapters\n";
        assert(result.seconds==65 && result.count==2 && result.chapter[1]==20);
    }
    std::cout<<"PASS book clocks, chapter bounds, invalid boxes, seek clamps, Voice EQ and bypass\n";
}
