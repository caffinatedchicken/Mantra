// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/metadata_photo.h"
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
    assert(bands.size()==2 && bands[0].release.empty() && bands[0].artist_id==a && bands[0].label.find("1988")!=string::npos);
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
    const string base="https://upload.wikimedia.org/wikipedia/commons/thumb/1/1b/";
    const string url=base+"Bj%C3%B6rk_Band.JPG/500px-Bj%C3%B6rk_Band.JPG";
    auto old=photo_route(url,"Björk Band.JPG");
    assert(old.host && wstring(old.host)==L"upload.wikimedia.org");
    auto current=photo_route("https://thumb.wikimedia.org"+old.path,"Björk Band.JPG");
    assert(current.host && wstring(current.host)==L"thumb.wikimedia.org" && current.path==old.path);
    const string tags="?utm_source=commons.wikimedia.org&utm_campaign=imageinfo";
    for(auto suffix:{tags,tags+"&utm_content=thumbnail"}){
        auto tagged=photo_route("https://thumb.wikimedia.org"+old.path+suffix,"Björk Band.JPG");
        assert(tagged.host && wstring(tagged.host)==L"thumb.wikimedia.org" && tagged.path==old.path);
        assert(!photo_route(url+suffix,"Other.JPG").host);
        assert(!photo_route("https://other.invalid"+old.path+suffix,"Björk Band.JPG").host);
        assert(!photo_route(url+suffix+"&next=other","Björk Band.JPG").host);
        assert(!photo_route(url+suffix+"#x","Björk Band.JPG").host);
    }
    assert(!photo_route(url+"?utm_source=other.invalid&utm_campaign=imageinfo","Björk Band.JPG").host);
    assert(!photo_route(url+tags+"&utm_campaign=imageinfo","Björk Band.JPG").host);
    assert(!photo_route(url+tags+"&utm_content=thumbnail%2fother","Björk Band.JPG").host);
    for(string origin:{"http://thumb.wikimedia.org","https://thumb.wikimedia.org.bad.invalid",
                       "https://thumb.wikimedia.org@bad.invalid","https://thumb.wikimedia.org:443",
                       "https://other.wikimedia.org","https://bad.invalid"})
        assert(!photo_route(origin+old.path,"Björk Band.JPG").host);
    assert(!photo_route("https://thumb.wikimedia.org"+old.path+"#x","Björk Band.JPG").host);
    assert(!photo_route(url,"Other.JPG").host);
    assert(!photo_route(url+"?a=b","Björk Band.JPG").host);
    assert(!photo_route("https://fake.invalid/"+url,"Björk Band.JPG").host);
    assert(!photo_route(base+"A%2fB.jpg/500px-A%2fB.jpg","A/B.jpg").host);
    assert(!photo_name("File.jpg|File2.jpg") && !photo_name("..\\foo.jpg") && !photo_name("Photo.svg"));
    assert(bounded_json(R"({"relations":[{"type":"wikidata","url":{"resource":"https://www.wikidata.org/wiki/Q1?other"}}]})",doc));
    assert(wikidata_id(doc).empty());
    assert(bounded_json(R"({"LicenseShortName":{"value":"CC BY 4.0"},"LicenseUrl":{"value":"https://fake.invalid"}})",doc));
    assert(photo_license(doc).empty());
    std::vector<unsigned char> data={255,216,255,224,1,2};
    assert(photo_credit(data).empty() && credit_photo(data,"Band - CC0"));
    assert(photo_credit(data)=="Band - CC0");
    data[4]=255;
    assert(photo_credit(data).empty());
}
