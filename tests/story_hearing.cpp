// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/story_hearing_store.h"
#include <cassert>
#include <cstdio>
#include <random>
using namespace hearing;
static void u32(std::ostream&f,unsigned v){for(int i=0;i<4;i++)f.put(char(v>>(8*i)));}
static void u16(std::ostream&f,unsigned v){f.put(char(v));f.put(char(v>>8));}
static void make_wav(const std::string&path){
    std::ofstream f(path,std::ios::binary);
    unsigned n=48000;
    f.write("RIFF",4);u32(f,36+n*2);f.write("WAVEfmt ",8);u32(f,16);u16(f,1);u16(f,1);u32(f,16000);u32(f,32000);u16(f,2);u16(f,16);f.write("data",4);u32(f,n*2);
    std::mt19937 rng(123);for(unsigned i=0;i<n;++i){int v=i<16000?0:i<32000?int(12000*sin(i*2*3.141592653589793*400/16000)):int(rng()%24001)-12000;u16(f,(unsigned)v);}
}
static std::vector<Speech> stub(const std::string&path,unsigned file){
    std::vector<float>s;assert(wav(path,s)&&s.size()==48000);assert(!energy_speech(s));
    return {{100,1000,file?"forest trees leaves birds":"market street village square"}};
}
static std::vector<Speech> resume(Store&db,const std::string&key,const std::string&file,bool interrupt,unsigned&calls){
    auto p=plan({3000,3000});assert(p.size()==2&&p[1].offset==3000);
    std::vector<Speech> out;
    for(size_t i=0;i<p.size();++i){
        std::string body;bool found=false;unsigned dropped=0;
        assert(db.load(key,(unsigned)i,body,dropped,found));
        if(!found){auto s=stub(file,p[i].file);++calls;body=encode(s);assert(db.save(key,(unsigned)i,body,0));}
        std::vector<Speech> part;assert(decode(body,3000,part));merge(out,part,p,i);
        if(interrupt)break;
    }return out;
}
static void grouping(){
    constexpr size_t hz=16000;
    auto windows=speech_windows({{40*hz,42*hz},{2*hz,4*hz},{hz,3*hz},
        {4*hz+8000,7*hz},{42*hz,80*hz},{99*hz,110*hz},{101*hz,102*hz},
        {9*hz,8*hz}},100*hz);
    assert(windows.size()==4);
    assert(windows[0].start==hz&&windows[0].end==7*hz);
    assert(windows[1].start==40*hz&&windows[1].end==68*hz);
    assert(windows[2].start==68*hz&&windows[2].end==80*hz);
    assert(windows[3].start==99*hz&&windows[3].end==100*hz);
    assert(speech_windows({},100*hz).empty());
    // Each three seconds: 2.4 s speech and 0.6 s pause, for ten minutes.
    // Previously one Whisper call per region; now every window owns its
    // original samples, with no reordered, truncated or duplicated speech.
    std::vector<AudioRange> regions;
    for(size_t t=0;t<600*hz;t+=3*hz)regions.push_back({t,t+24*hz/10});
    auto batched=speech_windows(regions,600*hz);
    assert(regions.size()==200&&batched.size()==23);
    size_t i=0,last_end=0;
    for(auto w:batched){
        assert(w.start>=last_end&&w.start<w.end&&w.end-w.start<=whisper_window_samples);
        for(;i<regions.size()&&regions[i].start<w.end;++i)
            assert(w.start<=regions[i].start&&regions[i].end<=w.end);
        last_end=w.end;
    }
    assert(i==regions.size());
    printf("PASS VAD grouping, bounded sample offsets and coverage: %zu -> %zu calls per synthetic ten-minute chunk\n",regions.size(),batched.size());
}
static void repetition(){
    const char* dialogue[]={
        "No, no, no, he whispered as the dungeon collapsed.",
        "Run, run, run! The boss chamber is flooding.",
        "Ha ha ha, laughed the innkeeper.",
        "The tavern was very, very, very loud.",
        "No no no no, he said.",
        "Go go go go go, he shouted as the castle gates fell."
    };
    std::vector<Speech> s;
    for(unsigned i=0;i<sizeof(dialogue)/sizeof(*dialogue);++i)s.push_back({i*5000,i*5000+4000,dialogue[i]});
    assert(filter(s)==0&&s.size()==sizeof(dialogue)/sizeof(*dialogue));
    for(unsigned i=0;i<s.size();++i)assert(s[i].text==dialogue[i]);
    assert(loop(words("no no no no no")));
    assert(loop(words("trees leaves trees leaves trees leaves")));
    assert(loop(words("the forest the forest the forest the forest surrounds us")));
    assert(loop(words("the dungeon collapsed the dungeon collapsed the dungeon collapsed")));
    assert(!loop(words("trees leaves trees leaves trees leaves and the wind blew hard outside")));
    assert(loop(words("level up level up level up")));
    puts("PASS emphatic LitRPG dialogue retained, dominant repetition loops rejected");
}
int main(int argc,char**argv){
    grouping();repetition();
    assert(argc==3);std::string dbfile=argv[1],file=argv[2];make_wav(file);
    auto p=plan({1200000,42000});assert(p.size()==4&&p[1].start==597000&&p[2].start==1194000&&p[3].offset==1200000);
    std::vector<Speech> merged;merge(merged,{{598000,600000,"boundary word"}},p,0);
    merge(merged,{{1000,3000,"boundary word"},{5000,7000,"next sentence"}},p,1);
    assert(merged.size()==2&&merged[0].start==598000&&merged[1].start==602000);
    std::vector<Speech> s={{0,3000,"♪"},{5000,8000,"[Music]"},{10000,13000,"(applause)"},{15000,18000,"..."},{20000,25000,"thank you for watching"},{28000,31000,"please subscribe"},{34000,37000,"subtitles by unknown"},{40000,50000,"forest"},{52000,52100,"one two three four five six"},{55000,59000,"trees leaves trees leaves trees leaves"},{61000,63000,"same phrase"},{64000,66000,"same phrase"},{67000,69000,"same phrase"},{72000,76000,"The forest had trees and birds."}};
    assert(filter(s)==13&&s.size()==1&&s[0].start==72000);
    // Filler used as dialogue is not discarded when neighbouring speech exists.
    s={{1000,3000,"he said"},{3100,5100,"thank you for watching"},{5200,7400,"then he left"}};assert(filter(s)==0);
    unsigned calls=0;
    {Store db;assert(db.open(dbfile)&&db.prepare("book/6000","modelA/vadA/en"));
        assert(resume(db,"book/6000",file,true,calls).size()==1&&calls==1);}
    {Store db;assert(db.open(dbfile)&&db.prepare("book/6000","modelA/vadA/en"));
        auto a=resume(db,"book/6000",file,false,calls);assert(calls==2&&a.size()==2&&a[1].start==3100);
        auto b=resume(db,"book/6000",file,false,calls);assert(calls==2&&encode(a)==encode(b));
        assert(db.prepare("book/6000","modelB/vadA/en"));resume(db,"book/6000",file,false,calls);assert(calls==4);
        assert(db.prepare("book/6000","modelB/vadA/da"));resume(db,"book/6000",file,false,calls);assert(calls==6);
        assert(db.reset("book/6000")&&db.prepare("book/6000","modelB/vadA/da"));resume(db,"book/6000",file,false,calls);assert(calls==8);}
    puts("PASS hearing WAV, stationary gate, filters, overlap, two-file offsets, resume, model/language invalidation, deletion");
}
