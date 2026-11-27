// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/nav_search.h"
#include <cassert>
#include <cwctype>
int main(){
    auto contains=[](std::wstring label,std::wstring word){
        for(auto &c:label)c=std::towlower(c);
        for(auto &c:word)c=std::towlower(c);
        return label.find(word)!=label.npos;
    };
    auto terms=search_terms(L"  MoOn   battle  ");
    size_t matches=0;
    for(unsigned i=0;i<1200;i++){
        auto title=i==249 || i==250 || i==1199?L"Battle of Mice — Moon":L"Other Album";
        matches+=matches_album(title,terms,contains);
    }
    assert(matches==3);
    assert(!matches_album(L"Battle of Mice",terms,contains));
    assert(matches_album(L"Any album",search_terms(L" "),contains));
}
