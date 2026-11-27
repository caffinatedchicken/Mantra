// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/nav_quality.h"
#include <cassert>
#include <fstream>
#include <iterator>
int main(int argc,char **argv){
    assert(argc==3);
    for(int i=1;i<3;i++){
        std::ifstream f(argv[i],std::ios::binary);size_t bytes=0;
        auto read=[&](unsigned char *p,size_t n){bytes+=n;return bool(f.read((char*)p,n));};
        NavQuality q;std::string tag;
        assert(probe_flac(read,q,tag) && bytes<=256*1024);
        assert(q.bits==(i==1?16:24) && q.rate==(i==1?44100:96000));
    }
    unsigned char tags[]={0,0,0,0,1,0,0,0,11,0,0,0,'M','E','D','I','A','=','V','i','n','y','l'};
    assert(flac_medium(tags,sizeof(tags))=="Vinyl");
    assert(flac_medium(tags,sizeof(tags)-1).empty());
    assert(same_login(L"https://server/sub/",L"me",L"https://server/sub",L"me"));
    assert(!same_login(L"https://server.evil/sub",L"me",L"https://server/sub",L"me"));
    assert(!same_login(L"https://server/sub",L"other",L"https://server/sub",L"me"));
    assert(!same_login(L"https://server/other",L"me",L"https://server/sub",L"me"));
}
