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
    page.estimate(90);page.align(2,200);
    assert(page.timed && !page.duration && page.index(200)==-1 && page.index(62300)==3);
    plain.estimate(0);assert(!plain.follows() && plain.lines.size()==3);
    auto approx=parse(L"First\n  \nSecond\nThird\nFourth",false);
    approx.estimate(40);
    assert(approx.lines.size()==4 && approx.index(0)==0 && approx.index(15000)==1);
    approx.align(2,15000);
    assert(approx.index(15000)==2 && approx.index(27499)==2 && approx.index(27500)==3);
    assert(approx.index(7500)==1 && approx.index(0)==0);
    approx.align(0,20000);
    assert(approx.index(20000)==0 && approx.index(25000)==1);
    approx.align(3,0);assert(approx.index(0)==3);
    auto single=parse(L"One",false);single.estimate(42);assert(!single.follows());
    puts("PASS lyrics privacy, timestamps, estimates, manual alignment, plain text and seeks");
}
