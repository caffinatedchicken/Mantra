// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/roulette.h"
#include "../src/nav_catalog.h"
#include <cassert>
#include <filesystem>
#include <sstream>
#include <cstring>
int main(int argc,char **argv){
    assert(argc==2);NavCatalog old;std::istringstream v1("MANTRA-NAV-1\n\"https://server\" \"user\" 1\n\"123\" \"Identical edition title\"");
    assert(read_catalog(v1,old) && old.albums[0].genre.empty());
    old.albums[0].genre="Metal";std::stringstream v2;assert(write_catalog(v2,old));
    NavCatalog restored;assert(read_catalog(v2,restored) && restored.albums[0].genre=="Metal");
    auto r=roulette_create();assert(r);
    for(unsigned i=0;i<3554;++i)assert(roulette_remote(r,L"server",std::to_string(i).c_str(),"Same title",L"Navidrome",i==3553?"Metal":""));
    unsigned seed=1;assert(roulette_scan(r,nullptr)==1);
    assert(roulette_draw(r,0,-1,&seed)==3553);
    assert(roulette_root(r,std::filesystem::path(argv[1]).wstring().c_str()) && roulette_scan(r,nullptr)==1);
    bool local=false,remote=false;int previous=-1;
    for(int i=0;i<100;i++){
        int chosen=roulette_draw(r,0,previous,&seed);assert(chosen!=previous);
        if(*roulette_server(r,chosen)){assert(!strcmp(roulette_album_id(r,chosen),"3553"));remote=true;}else local=true;
        previous=chosen;
    }
    assert(local && remote);roulette_free(r);
}
