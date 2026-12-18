// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/lyrics_text.h"
#include <cassert>
#include <cstdio>
int main(){
    using namespace living;
    Track t{L"Artist",L"Album",L"Tune & æ",45};
    assert(t.valid());
    for(auto invalid:{L"",L"C:\\music",L"nav://private",L"https://site",L"x?token=1",L"user@host",L"Bearer abc",L"\n"}){
        t.title=invalid;assert(!t.valid());
    }
    auto page=parse(L"[ar:artist]\n[01:02.30][00:12:8] repeat\r\n[00:02.003] first\n[00:59]\n[02:70]bad",true);
    assert(page.lines.size()==4 && page.lines[0].text==L"first" && page.lines[2].text==L"♪");
    assert(page.index(2002)==-1 && page.index(2003)==0 && page.index(12800)==1);
    assert(page.index(62300)==3 && page.index(9000)==0);
    assert(parse(L"[99999999999:00.11] overflow",true).lines.empty());
    assert(parse(L"[00:00.2222] bad",true).lines.empty());
    assert(parse(std::wstring(140000,'a'),false).lines.empty());
    assert(parse(std::wstring(5000,'\n'),false).lines.empty());
    auto plain=parse(L"One\r\n\nTwo",false);
    assert(plain.lines.size()==3 && plain.lines[2].text==L"Two" && plain.index(200)==-1);
    puts("PASS lyrics field privacy, timestamp bounds, multiple stamps, backseek and plain text");
}
