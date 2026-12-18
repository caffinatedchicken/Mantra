// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/metadata_cover.h"
#include <cassert>
using namespace forge_lookup;
int main(){
    const string a="12345678-0000-4000-8000-0123456789ab",b="87654321-0000-4000-8000-0123456789ab";
    assert(public_name(L"Björk") && public_name(L"Paradise Lost"));
    for(auto invalid:{L"",L" ",L"nav://s/t",L"https://x",L"D:\\Music",L"root/music/title",L"\\\\local\\share",L"foo?secret=1",L"user@host",L"bEaRer secret",L"one\ntwo",L"Token: hidden"})assert(!public_name(invalid));
    assert(!public_name(wstring(161,L'a')));
    assert(query(Provider::MusicBrainz,false,"Band","a\"b")=="release:\"a\\\"b\" AND artist:\"Band\"");
    assert(query(Provider::MusicBrainz,false,"","Album")=="release:\"Album\"");
    assert(query(Provider::MusicBrainz,true,"Artist","Private")=="artist:\"Artist\"");
    assert(mbid(a) && !mbid("garbage") && !mbid(a+"/more"));
    Json doc;
    assert(!bounded_json(string(49,'[')+string(49,']'),doc));
    assert(!bounded_json(string(1024*1024+1,' '),doc));
    assert(!bounded_json("{} {}",doc));
    assert(!bounded_json("{",doc));
    assert(bounded_json(R"({"artists":[{"id":"12345678-0000-4000-8000-0123456789ab","name":"Same","country":"GB","life-span":{"begin":"1988"}},{"id":"87654321-0000-4000-8000-0123456789ab","name":"Same","disambiguation":"Other group"},{"id":"not-an-id","name":"skip"},null]})",doc));
    auto bands=musicbrainz(doc,true);
    assert(bands.size()==2 && bands[0].release.empty() && bands[0].label.find("1988")!=string::npos);
    assert(bands[1].text.find("Other group")!=string::npos);
    assert(bounded_json(R"({"releases":[{"id":"12345678-0000-4000-8000-0123456789ab","release-group":{"id":"87654321-0000-4000-8000-0123456789ab"},"title":"Title","media":[{"format":"Vinyl"}],"artist-credit":[{"name":"Band"}],"label-info":[{"catalog-number":"TEST001"}]},{"id":"87654321-0000-4000-8000-0123456789ab","title":"Title","media":[{"format":"CD"}]}]})",doc));
    auto albums=musicbrainz(doc,false);
    assert(albums.size()==2 && albums[0].release==a && albums[1].release==b);
    assert(albums[0].label.find("Vinyl")!=string::npos && albums[0].label.find("TEST001")!=string::npos);
    assert(albums[0].text.find("release-group/"+b)!=string::npos);
    assert(bounded_json(R"({"query":{"pages":[{"title":"Test","lastrevid":172,"extract":"A description.\nSecond line."},{"title":"disambiguation","lastrevid":100,"extract":"something","pageprops":{"disambiguation":""}},{"title":"Missing source","extract":"skip"}]}})",doc));
    auto wiki=wikipedia(doc);
    assert(wiki.size()==1 && wiki[0].text.find("oldid=172")!=string::npos && wiki[0].text.find("CC BY-SA 4.0")!=string::npos);
    assert(wiki[0].text.find("\r\nSecond line.")!=string::npos);
    string file="mbid-"+a+"/mbid-"+a+"-12345_thumb500.jpg";
    const string first="https://archive.org/download/"+file;
    const string last="https://ia801234.us.archive.org/32/items/"+file;
    CoverRoute path(a);
    assert(CoverRoute("bad").path.empty());
    assert(!path.next(302,first) && !path.next(307,"http://archive.org/download/"+file));
    assert(!path.next(307,first+"?key=secret") && !path.next(307,first+"#x"));
    assert(!path.next(307,"https://archive.org.evil/download/"+file));
    assert(!CoverRoute(b).next(307,first));
    assert(path.next(307,first) && path.host=="archive.org");
    assert(!path.next(302,"https://ia12345.us.archive.org.attacker.org/32/items/"+file));
    assert(!path.next(302,"https://ia12345.us.archive.org/../items/"+file));
    assert(!path.next(302,last+"?redirect=x"));
    assert(path.next(302,last) && !path.next(302,last));
}
