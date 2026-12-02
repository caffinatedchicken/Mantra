#include "../src/mix_match.h"
#include <cassert>
int main(){
    std::map<std::wstring,MixTrack> m{{L"fear of the dark",{}},{L"one (live)",{}}};
    MixTrack t{L"live",L" Fear  of the Dark ",L"Live at Donington",L"Navidrome",24,192000};
    mix_consider(m,t);assert(m.begin()->second.path.empty());
    t.album=L"Fear of the Dark";t.path=L"mp3";t.mp3=true;mix_consider(m,t);
    t.path=L"flac";t.mp3=false;t.bits=16;t.rate=44100;mix_consider(m,t);
    t.album=L"Remastered";t.bits=24;t.rate=192000;mix_consider(m,t);
    assert(m.begin()->second.path==L"flac" && m.begin()->second.bits==16);
    t.title=L"One (Live)";t.album=L"Live at Wembley";mix_consider(m,t);assert(!m.at(L"one (live)").path.empty());
}
