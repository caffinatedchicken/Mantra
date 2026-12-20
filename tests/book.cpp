// SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <fstream>
#include <sstream>
#include <iostream>
#include "../src/book_index.h"
#include "../src/book_chapters.h"
#include "../src/book_tempo.h"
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
static void timeline(){
    const unsigned starts[]={100,20000,21000};
    auto pre=book_span(starts,3,65000,99);
    assert(pre.row==3 && pre.start==0 && pre.end==100);
    auto mid=book_span(starts,3,65000,20000);
    assert(mid.row==1 && mid.start==20000 && mid.end==21000);
    assert(book_span(starts,3,65000,65000).row==2);
    assert(book_span(nullptr,0,65000,30000).end==65000);
    assert(book_left(45000,150)==30 && book_left(45001,150)==31);
    assert(book_resume(31,65000,10)==21000 && !book_resume(2,65000,15) && !book_resume(UINT32_MAX,65000,0));
    assert(book_elapsed(48000ULL*604800,48000,100)==604800000);
    string data=";FFMETADATA1\n";
    for(unsigned i=0;i<127;i++)
        data+="[CHAPTER]\nTIMEBASE=1/44100\nSTART="+std::to_string(i*66150)+"\nEND=0\ntitle=Ø \\= A\\;B\n";
    auto list=book_index::chapters(data,200000);
    assert(list.size()==127 && list.back().ms==189000 && list[1].title=="Ø = A;B");
    for(string invalid:{"","TIMEBASE=1/0\nSTART=0","TIMEBASE=1/1\nSTART=1","TIMEBASE=1/1\nSTART=201",
                         "TIMEBASE=4294967295/1\nSTART=4294967295","TIMEBASE=1/2\nSTART=-1"})
        assert(book_index::chapters(data+"[CHAPTER]\n"+invalid,200000).empty());
    assert(book_index::chapters(data+string(1024*1024,'x'),200000).empty());
}
static void tempo(){
    for(unsigned speed:{75,100,125,150,175,200}){
        BookTempo engine;
        unsigned total=0,crossings=0;
        for(int block=0;block<2;block++){
            SceneClip clip{(int16_t*)malloc(4*CLIP_RATE),CLIP_RATE};
            auto original=clip.pcm;
            for(unsigned i=0;i<clip.frames;i++)
                clip.pcm[2*i]=clip.pcm[2*i+1]=int16_t(12000*sin(2*3.14159265359*250*i/CLIP_RATE));
            assert(engine.process(clip,speed,block==0,block==1));
            if(speed==100)assert(clip.pcm==original);
            total+=clip.frames;
            for(unsigned i=1;i<clip.frames;i++)if(clip.pcm[2*i-2]<0 && clip.pcm[2*i]>=0)++crossings;
            free(clip.pcm);
        }
        assert(abs(int(book_elapsed(total,CLIP_RATE,speed))-2000)<=1);
        assert(std::abs(crossings*double(CLIP_RATE)/total-250)<5);
    }
}
int main(int argc,char **argv){
    timeline();tempo();
    for(int version=0;version<=1;version++){
        auto movie=box("mvhd",be(version,1)+string(version?19:11,0)+be(1000,4)+be(7210500,version?8:4));
        auto chapters=box("chpl",be(1,1)+string(7,0)+be(2,1)+be(0,8)+be(1,1)+"A"+be(600000000,8)+be(1,1)+"B");
        auto data=box("mdat","test")+box("moov",movie+box("udta",chapters));
        auto index=parse(data);
        assert(index.seconds==7211 && index.count==2 && index.duration==7210500 && index.chapter[1]==60000);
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
        assert(result.seconds==65 && result.count==2 && result.chapter[1]==20000);
    }
    if(argc>2){
        std::ifstream in(argv[2],std::ios::binary);
        auto rows=book_index::chapters(string(std::istreambuf_iterator<char>(in),{}),65000);
        assert(rows.size()==2 && rows[0].title=="First" && rows[1].ms==20000 && rows[1].title=="Last Æ");
    }
    std::cout<<"PASS Storyteller timelines, 127 chapters, tempo and pitch, book clocks, chapter bounds, invalid boxes, seek clamps, Voice EQ and bypass\n";
}
