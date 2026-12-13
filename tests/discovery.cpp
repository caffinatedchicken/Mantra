#include "../src/roulette.h"
#include <cassert>
#include <string>
int main(){
    auto *r=roulette_create();unsigned seed=151;int64_t now=1800000000;
    for(int i=0;i<20000;i++){
        auto id=std::to_string(i);
        assert(roulette_remote(r,L"fixture",id.c_str(),id.c_str(),L"fixture","Rock;Jazz"));
        roulette_remote_details(r,i%2?D_AMPACHE:D_NAVIDROME,i?"Large artist":"Small artist",i%2?1984:2001);
    }
    DiscoveryFilter f{};f.genre=-1;f.max_count=-1;f.artist="Small artist";f.mode=D_ARTISTS;
    assert(roulette_discover(r,&f,-1,now,&seed)==0);
    f.library=D_AMPACHE;assert(roulette_discover(r,&f,-1,now,&seed)==-1);
    f.library=D_NAVIDROME;f.year=2001;f.subgenre="Jazz";assert(roulette_discover(r,&f,-1,now,&seed)==0);
    f.bits=24;assert(roulette_discover(r,&f,-1,now,&seed)==-1);f.bits=0;
    ListeningStats h{};h.plays=4;h.last_play=now-100*86400;h.favourite=1;roulette_stats(r,0,h);
    f.mode=D_FORGOTTEN;assert(roulette_discover(r,&f,-1,now,&seed)==0);
    f.exclude_played_since=now-365*86400;assert(roulette_discover(r,&f,-1,now,&seed)==-1);
    roulette_free(r);r=roulette_create();
    for(int i=0;i<101;i++){std::string id=std::to_string(i);roulette_remote(r,L"server",id.c_str(),"Album",L"Server","Rock");
        roulette_remote_details(r,D_NAVIDROME,i?"Large":"Small",1980);}
    f={};f.max_count=-1;f.genre=-1;f.mode=D_SURPRISE;int small=0;
    for(int i=0;i<3000;i++)small+=roulette_discover(r,&f,-1,now,&seed)==0;
    assert(small>1300 && small<1700);
    roulette_free(r);
}
