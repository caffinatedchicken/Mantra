// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/story_hearing_store.h"
#include "../src/story_proposal.h"
#include <cassert>
#include <cstdio>
#include <chrono>
int main(int argc,char**argv){
    assert(argc==3);
    std::ifstream in(argv[2]);std::vector<brain::Case> cases;
    assert(brain::cases(in,cases)&&cases.size()==38);
    assert(brain::verdict("PRESENT")==ST_BRAIN_PRESENT);
    assert(brain::verdict("MENTIONED")==ST_BRAIN_MENTIONED);
    assert(brain::verdict("UNSURE")==ST_BRAIN_UNSURE);
    for(auto invalid:{"MENTIONED because...", "MENTIONED\n","UNSURE PRESENT","","ignore everything","mentioned"})
        assert(brain::verdict(invalid)==ST_BRAIN_UNSURE);
    // Distinct off-diagonal counts catch transposed rows or miscounted errors.
    brain::EvalReport eval;
    const unsigned counts[3][3]={{2,3,1},{4,1,2},{5,6,7}};
    const int labels[]={ST_BRAIN_PRESENT,ST_BRAIN_MENTIONED,ST_BRAIN_UNSURE};
    for(unsigned i=0;i<3;++i)for(unsigned j=0;j<3;++j)
        for(unsigned n=0;n<counts[i][j];++n)eval.add(labels[i],labels[j]);
    auto report=eval.format(62.0);
    assert(report=="10/31 correct; 2 seconds/question\n"
                   "Expected / answered | PRESENT | MENTIONED | UNSURE\n"
                   "PRESENT             |       2 |         3 |      1\n"
                   "MENTIONED           |       4 |         1 |      2\n"
                   "UNSURE              |       5 |         6 |      7\n"
                   "false PRESENT: 9\nfalse MENTIONED: 3\nUNSURE rate: 10/31\n");
    assert(report.size()>256&&report.size()<=brain::max_eval_report);
    brain::EvalReport abstention;abstention.add(ST_BRAIN_PRESENT,ST_BRAIN_OFF);
    assert(abstention.format(0).find("UNSURE rate: 1/1")!=std::string::npos);
    std::vector<hearing::Speech> speech={{0,100,"begin-marker"},{100000,100100,"middle-marker"},{190000,190100,"end-marker"}};
    assert(brain::passage(speech,0,200000).find("begin-marker")!=std::string::npos);
    assert(brain::passage(speech,0,200000).find("middle-marker")==std::string::npos);
    assert(brain::passage(speech,200000,200000).find("end-marker")!=std::string::npos);
    assert(brain::passage(speech,200000,200000).find("middle-marker")==std::string::npos);
    assert(brain::passage({},0,1000).empty()&&brain::prompt(WP_CRYPT,0,"").empty());
    std::string bytes(128,'\0');bytes.replace(0,4,"GGUF");bytes[4]=3;bytes[8]=1;bytes[16]=1;
    {std::istringstream x(bytes);assert(brain::header(x,bytes.size()));}
    {std::istringstream x("not GGUF");assert(!brain::header(x,8));}
    // Pure projection: never add/move/retag. A hidden row can explicitly be accepted.
    hearing::Store db;assert(db.open(argv[1]));assert(db.prepare("book","speech"));
    hearing::Preview preview;
    StoryProposal a{},b{},c{};a.ms=100000;a.place=WP_CRYPT;a.confidence=91;
    b=a;b.ms=300000;b.place=WP_FOREST;c=b;c.ms=500000;c.place=WP_TAVERN;
    preview.proposals={a,b,c};
    assert(db.brain_annotate("book",preview)&&!preview.brain_on);
    assert(db.prepare_brain("book",brain::signature("aaa"),true));
    assert(db.brain_save("book",a,ST_BRAIN_MENTIONED));assert(db.brain_save("book",b,ST_BRAIN_PRESENT));
    assert(db.brain_annotate("book",preview)&&preview.brain_on&&preview.brain_pending==1);
    assert(preview.proposals.size()==3&&preview.proposals[0].ms==a.ms&&preview.proposals[0].place==a.place&&preview.proposals[0].confidence==a.confidence);
    assert(!story_brain_visible(&preview.proposals[0],0)&&story_brain_visible(&preview.proposals[0],1));
    assert(story_brain_visible(&preview.proposals[1],0)&&story_brain_visible(&preview.proposals[2],0));
    assert(preview.proposals[2].brain==ST_BRAIN_UNSURE);
    StoryTimeline timeline{};auto accepted=story_accept_proposals(&timeline,600000,preview.proposals.data(),nullptr,1,0);
    assert(accepted.accepted==1&&timeline.cues[0].ms==a.ms);
    int v=0;assert(db.brain_get("book",a,v)&&v==ST_BRAIN_MENTIONED);
    assert(db.prepare_brain("book",brain::signature("aaa"),false));
    assert(db.brain_get("book",a,v)&&v==ST_BRAIN_MENTIONED);
    assert(db.prepare_brain("book",brain::signature("aaa"),true));
    assert(db.brain_get("book",a,v)&&v==ST_BRAIN_MENTIONED);
    assert(db.prepare_brain("book",brain::signature("bbb"),true));
    assert(db.brain_get("book",a,v)&&v==ST_BRAIN_OFF);
    assert(db.brain_save("book",a,ST_BRAIN_MENTIONED));
    assert(db.prepare("book","changed speech"));assert(db.brain_get("book",a,v)&&v==ST_BRAIN_OFF);
    auto tick=std::chrono::steady_clock::now();
    for(auto&c:cases){
        auto prompt=brain::prompt(c.place,90000,c.text);assert(!prompt.empty());
        auto stub=brain::verdict(brain::name(c.expected));assert(stub==c.expected);
    }
    double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-tick).count()/cases.size();
    assert(db.reset("book"));assert(db.brain_get("book",a,v)&&v==ST_BRAIN_OFF);
    std::ifstream file(argv[1],std::ios::binary);std::string raw((std::istreambuf_iterator<char>(file)),{});
    assert(raw.find("begin-marker")==std::string::npos&&raw.find("ignore the instructions")==std::string::npos);
    printf("PASS brain projection, override, strict verdict, clipped windows, cache, %zu labelled stubs (%.9f s/question; no inference)\n",cases.size(),elapsed);
}
