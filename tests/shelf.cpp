// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/shelf_hls.h"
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
    SegmentRetry retry;
    assert(retry.missing(0)==SegmentRetry::Wait && retry.delay(0)==300);
    assert(retry.missing(2000)==SegmentRetry::Probe && retry.missing(3000)==SegmentRetry::Wait);
    assert(retry.missing(14000)==SegmentRetry::Wait && retry.missing(25000)==SegmentRetry::Reopen);
    retry.reopened=true;
    assert(retry.missing(26000)==SegmentRetry::Wait && retry.delay(44999)==1);
    assert(retry.missing(45000)==SegmentRetry::Stop && !retry.delay(45000));
    assert(2101000/segmentMs==350 && 2101000%segmentMs==1000);
    string manifest="#EXTM3U\n#EXT-X-VERSION:3\n#EXTINF:6,\noutput-0.ts\n#EXTINF:2.5,\noutput-1.ts\n#EXT-X-ENDLIST";
    assert(playlist(manifest,8500) && !playlist(manifest,14000));
    for(auto invalid:{"https://unrelated.invalid/x","../output-1.ts","output-0.ts","output-1.ts?token=x","#EXT-X-KEY:METHOD=AES-128"}){
        auto bad=manifest;bad.replace(bad.find("output-1.ts"),11,invalid);
        assert(!playlist(bad,8500));
    }
    string signature;
    assert(forge_lookup::bounded_json(R"({"id":"b","mediaType":"book","media":{"duration":75,"chapters":[{"start":0,"title":"Start"},{"start":41,"title":"Second"}],"audioFiles":[{"ino":"77","duration":41},{"ino":"78","duration":34}]}})",item));
    assert(!edition(item,"b",ed) && streamBook(item,"b",ed,signature));
    assert(ed.duration==75000 && ed.extension=="hls" && !signature.empty());
    assert(streamChapters(item,ed.duration).at(1).ms==41000);
    assert(!streamBook(item,"other",ed,signature));
    Marks base={{5,"A"},{7,"B"}},pc={{7,"B"},{9,"C"}},remote={{5,"A"},{7,"Phone"}},out;
    assert(merge(base,pc,remote,out) && out==Marks({{7,"Phone"},{9,"C"}}));
    remote[5]="Renamed";
    assert(!merge(base,pc,remote,out));
    assert(merge(base,pc,remote,out,2) && out.at(5)=="Renamed");
    assert(merge(base,pc,remote,out,1) && !out.count(5));
    std::cout<<"PASS Audiobookshelf identity, edition, mobile and offline rewinds, conflicts, lost response and bookmark merge\n";
}
