// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/shelf_sync.h"
#include <cassert>
#include <iostream>
using namespace shelf;
int main(){
    assert(endpoint("https://abs.example:8443/books") && endpoint("https://[::1]:8443"));
    for(auto s:{"http://books","https://u@host","https://foo/../bar","https://x?token=1","https://foo/%2e","https://x\\s"})
        assert(!endpoint(s));
    assert(!identifier("../other") && !identifier("id?next") && identifier("li_1-2"));
    Json item;
    assert(forge_lookup::bounded_json(R"({"id":"b","mediaType":"book","media":{"audioFiles":[{"ino":"28","duration":6600,"metadata":{"size":4000000000,"ext":".m4b","mtimeMs":100}}]}})",item));
    Edition ed;
    assert(edition(item,"b",ed) && !edition(item,"c",ed));
    assert(ed.fits(6600070,4000000000) && !ed.fits(6610000,4000000000) && !ed.fits(6600000,40));
    auto other=ed;other.modified++;
    assert(!other.same(ed));
    Json raw;
    assert(forge_lookup::bounded_json(R"({"libraryItemId":"b","lastUpdate":500,"currentTime":420,"isFinished":false})",raw));
    Progress phone;
    assert(progress(raw,ed,phone) && phone.ms==420000);
    Journal j;
    assert(j.plan(phone)==Plan::Pull);
    j.accept(phone);
    Progress rewind{15000,600,false};
    assert(j.plan(rewind)==Plan::Pull); // phone deliberately went back
    j.local.ms=10000;j.frames=48000;j.dirty=true;
    auto restarted=j;
    assert(restarted.plan(phone)==Plan::Push); // offline PC deliberately went back
    assert(restarted.plan(rewind)==Plan::Conflict);
    assert(restarted.plan({420000,510,false})==Plan::Conflict);
    assert(restarted.plan({6600000,700,true})==Plan::Conflict);
    restarted.sending=true;
    assert(restarted.plan({10000,800,false})==Plan::Accepted); // response lost
    restarted.accept({10000,800,false});
    assert(restarted.frames==0 && restarted.plan({10000,800,false})==Plan::Same);
    Marks base={{5,"A"},{7,"B"}},pc={{7,"B"},{9,"C"}},remote={{5,"A"},{7,"Phone"}},out;
    assert(merge(base,pc,remote,out) && out==Marks({{7,"Phone"},{9,"C"}}));
    remote[5]="Renamed";
    assert(!merge(base,pc,remote,out));
    assert(merge(base,pc,remote,out,2) && out.at(5)=="Renamed");
    assert(merge(base,pc,remote,out,1) && !out.count(5));
    std::cout<<"PASS Audiobookshelf identity, edition, mobile and offline rewinds, conflicts, lost response and bookmark merge\n";
}
