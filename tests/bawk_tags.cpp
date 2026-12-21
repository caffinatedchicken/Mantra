// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/bawk_tags.h"
#include <atomic>
#include <cassert>
#include <map>
#include <vector>
int main(){
    using namespace bawk_fm;
    using Key=std::pair<std::wstring,std::string>;
    struct List {
        std::atomic<bool> done{false};
        bool ok=false;
        std::vector<std::wstring> songs;
        std::vector<Tags> presenter;
    } list;
    std::wstring key=L"{00000000-0000-0000-0000-000000000001}";
    auto one=L"nav://"+key+L"/31\\01 · Do not read me.flac";
    auto two=L"nav://"+key+L"/32\\02 · Never read this.mp3";
    std::map<Key,std::string> albums{{{key,"1"},"A"},{{key,"2"},"A"}};
    std::map<Key,List*> lists;
    auto get=[&](auto &s){return cached(s,albums,lists);};
    assert(!get(one) && lists.empty());
    lists[{key,"A"}]=&list;
    list.songs={one,two};
    list.presenter={tags(L"Hønen",L"Første",L"Nat"),tags(L"Guest",L"Next",L"C:\\private")};
    assert(!get(one));
    list.done=true;
    assert(!get(one));
    list.ok=true;
    assert(get(one) && get(one)->artist==L"Hønen" && get(one)->title==L"Første");
    assert(get(two) && get(two)->artist==L"Guest" && get(two)->album.empty());
    auto wrong=two+L".flac";
    assert(!get(wrong));
    wrong=two;wrong[42]=L'2';
    assert(!get(wrong));
    for(auto invalid:{L"",L" ",L"https://fixture.invalid",L"mail@example.org",L"\n",L"\u202e",L"<|im_start|>"}){
        list.presenter[1]=tags(L"Guest",invalid,L"");
        assert(!get(two));
    }
    list.presenter[1]=tags(std::wstring(160,L'X'),L"Next",L"");
    assert(!get(two));
    list.presenter.clear();
    assert(!get(one));
}
