// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/roulette.h"
#include "../src/rabbit_quality.h"
#include <cassert>
#include <filesystem>
#include <set>
int main(int argc,char **argv){
    assert(argc==2);
    Roulette *r=roulette_create();
    assert(roulette_root(r,std::filesystem::path(argv[1]).wstring().c_str()));
    assert(roulette_scan(r,nullptr)==1 && roulette_count(r)==3);
    std::set<std::wstring> found;
    for(int i=0;i<3;i++){
        unsigned bits,rate;
        roulette_resolution(r,i,&bits,&rate);
        found.insert(rabbit_quality(bits,rate,false));
    }
    roulette_free(r);
    assert(rabbit_quality(0,44100,true,320)==L"MP3 / 320 kbps");
    assert(found.count(L"16-bit / 44.1 kHz") && found.count(L"24-bit / 96 kHz") && found.count(L"24-bit / 192 kHz"));
    assert(rabbit_quality(0,0,true)==L"MP3" && rabbit_quality(0,0,false)==L"Unknown");
    assert(rabbit_quality(24,0,false)==L"24-bit" && rabbit_quality(0,48000,false)==L"48 kHz");
}
