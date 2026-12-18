// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/metadata_photo.h"
#include <cassert>
#include <cstring>
#include <map>
#include <mutex>
#include <atomic>
using std::wstring;
using std::string;
using BYTE=unsigned char;
using DWORD=unsigned;
using ULONGLONG=unsigned long long;
static ULONGLONG now_ms=1000;
static auto GetTickCount64(){return now_ms;}
static void Sleep(unsigned amount){now_ms+=amount;}
static wstring wide(const string &s){return {s.begin(),s.end()};}
static string utf8(const wstring &w){return {w.begin(),w.end()};}
static string encoded(const string &s){return s;}
struct MetadataPolicy {std::atomic<bool> cancelled{false};};
struct Reply {wstring host;int status;string body;wstring location{};};
static std::vector<Reply> replies;
static wstring last_path;
struct Request {
    bool proxy=false;
    const wchar_t *failure()const{return L"Proxy unavailable";}
    int status=0;
    long long length=-1;
    const wchar_t *retry_after=L"";
    string body;
    wstring location;
    bool open(const wchar_t *host,unsigned port,const wchar_t *path,void *form,const MetadataPolicy *policy){
        assert(policy && !form && !policy->cancelled && port==443);
        assert(!replies.empty() && replies.front().host==host);
        auto r=replies.front();replies.erase(replies.begin());
        last_path=path;status=r.status;body=r.body;length=body.size();location=r.location;
        proxy=status==0;
        return status!=0;
    }
    bool read(void *buffer,DWORD n,DWORD *got){
        *got=std::min(n,(DWORD)body.size());
        memcpy(buffer,body.data(),*got);body.erase(0,*got);return true;
    }
    wstring cover_location(){return location;}
};
namespace metadata_archive {
struct Entry{bool image=false;};
static bool decode(Entry &e,bool jpg,const std::vector<BYTE> &b){
    return e.image=jpg && (b==std::vector<BYTE>({1,2,3}) || !forge_lookup::photo_credit(b).empty());
}
}
namespace rabbit {
#include "../src/brainz_retry.h"
#include "../src/brainz_request.inc"
}
namespace forge_lookup {
#include "../src/metadata_fetch.inc"
}
int main(){
    using namespace forge_lookup;
    const string id="12345678-0000-4000-8000-0123456789ab";
    const auto mb=L"musicbrainz.org";
    replies={{mb,0,""}};
    Job offlineProxy;search(offlineProxy,"offline");
    assert(offlineProxy.message==L"Proxy unavailable" && replies.empty());
    replies={{mb,503,""},{mb,429,""},{mb,200,R"({"releases":[{"id":"12345678-0000-4000-8000-0123456789ab","title":"Test Record"}]})"}};
    Job album;search(album,"sample");
    assert(replies.empty() && album.rows.size()==1 && album.rows[0].release==id && now_ms>=7000);
    assert(last_path.find(L"/ws/2/release/")==0);
    Job hit;search(hit,"sample");
    assert(hit.rows.size()==1);
    now_ms+=600001;
    replies={{mb,0,""}};
    Job offline;search(offline,"sample");
    assert(replies.empty() && offline.rows.empty() && !offline.message.empty());
    // A gateway error must not poison the cache or cause a provider switch.
    replies={{mb,502,""},{mb,502,""},{mb,502,""}};
    Job failed;search(failed,"gateway");
    assert(replies.empty() && failed.rows.empty() && failed.message.find(L"HTTP 502")!=wstring::npos);
    replies={{mb,502,""},{mb,200,R"({"releases":[{"id":"12345678-0000-4000-8000-0123456789ab","title":"Recovered"}]})"}};
    Job recovered;search(recovered,"gateway");
    assert(replies.empty() && recovered.rows.size()==1 && recovered.message.empty());
    // A failed artist search must preserve the actual error for the preview.
    replies={{mb,503,""},{mb,503,""},{mb,503,""}};
    Job busy;busy.artist=true;search(busy,"busy band");
    assert(replies.empty() && busy.rows.empty() && busy.message.find(L"HTTP 503")!=wstring::npos);
    replies={{mb,200,R"({"artists":[]})"}};
    Job none;none.artist=true;search(none,"busy band");
    assert(replies.empty() && none.rows.empty() && none.message.find(L"No matches")!=wstring::npos);
    Job cancelled;cancelled.policy.cancelled=true;search(cancelled,"skip");
    assert(cancelled.rows.empty());
    Job wiki;wiki.provider=Provider::Wikipedia;
    replies={{L"en.wikipedia.org",200,R"({"query":{"pages":[{"title":"Test","lastrevid":10,"extract":"Introduction."}]}})"}};
    search(wiki,"sample");
    assert(wiki.rows.size()==1 && wiki.rows[0].release.empty() && last_path.find(L"explaintext=1")!=wstring::npos);
    const auto caa=L"coverartarchive.org";
    auto file=wide("mbid-"+id+"/mbid-"+id+"-12345_thumb500.jpg");
    replies={{caa,307,"",L"https://archive.org/download/"+file},{L"archive.org",302,"",L"https://ia801234.us.archive.org/32/items/"+file},{L"ia801234.us.archive.org",200,string("\1\2\3",3)}};
    Job image;cover(image,id);
    assert(image.thumbnail.image && replies.empty());
    replies={{caa,307,"",L"https://unapproved.invalid/file.jpg"}};
    Job unsafe;cover(unsafe,id);assert(!unsafe.thumbnail.image && replies.empty());
    replies={{caa,200,string(2*1024*1024+1,'x')}};
    Job big;cover(big,id);assert(!big.thumbnail.image && big.bytes.empty() && big.message.find(L"2 MiB")!=wstring::npos);
    replies={{caa,404,""},{caa,502,""},{caa,200,"invalid"}};
    Job missing;cover(missing,id);assert(missing.message.find(L"404")!=wstring::npos);
    Job unavailable;cover(unavailable,id);assert(unavailable.message.find(L"502")!=wstring::npos);
    Job unreadable;cover(unreadable,id);assert(unreadable.message.find(L"JPEG")!=wstring::npos);
    assert(replies.empty());
    const auto commons=L"commons.wikimedia.org",upload=L"upload.wikimedia.org";
    const string photo=R"({"query":{"pages":[{"imageinfo":[{"mime":"image/jpeg","thumburl":"https://upload.wikimedia.org/wikipedia/commons/thumb/a/a0/Band.jpg/500px-Band.jpg","extmetadata":{"Artist":{"value":"<a>Photo Author</a>"},"LicenseShortName":{"value":"CC0"}}}]}]}})";
    replies={{mb,200,R"({"relations":[{"type":"wikidata","url":{"resource":"https://www.wikidata.org/wiki/Q123"}}]})"},
             {L"www.wikidata.org",200,R"({"claims":{"P18":[{"rank":"deprecated","mainsnak":{"datatype":"commonsMedia","datavalue":{"value":"Old.jpg"}}},{"rank":"normal","mainsnak":{"datatype":"commonsMedia","datavalue":{"value":"Band.jpg"}}}]}})"},
             {commons,200,photo},{upload,200,"\xff\xd8\xff\xe0"}};
    Job artist;artist.artist=true;portrait(artist,id);
    assert(replies.empty() && artist.thumbnail.image && photo_credit(artist.bytes).find("Photo Author")!=string::npos);
    replies={{commons,200,photo},{upload,302,"",L"https://unapproved.invalid/file.jpg"}};
    Job redirect;redirect.artist=true;portrait(redirect,"Band.jpg");
    assert(replies.empty() && !redirect.thumbnail.image);
    replies={{commons,200,photo}};
    Job other;other.artist=true;portrait(other,"Different.jpg");
    assert(replies.empty() && !other.thumbnail.image);
}
