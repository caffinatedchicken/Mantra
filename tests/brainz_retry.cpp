// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/brainz_retry.h"
#include <cassert>
#include <vector>
void check(std::vector<BrainzBusy> replies,std::vector<unsigned> delays,bool expected){
    size_t attempt=0;
    std::vector<unsigned> observed;
    bool ok=retry_musicbrainz([&](BrainzBusy &busy){
        busy=replies.at(attempt++);return busy.status==200;
    },[&](unsigned ms){observed.push_back(ms);});
    assert(ok==expected && observed==delays && attempt==replies.size());
}
int main(){
    check({{502,{}},{200,{}}},{2000},true);
    check({{502,L"3"},{502,{}},{502,{}}},{3000,4000},false);
    check({{502,L"60"}},{},false);
    check({{503,{}},{200,{}}},{2000},true);
    check({{429,L"5"},{503,{}},{503,{}}},{5000,4000},false);
    check({{503,L"120"}},{},false);
    check({{503,L"Wed, 02 Dec 2026 10:00:00 GMT"}},{},false);
    check({{403,{}}},{},false);
}
