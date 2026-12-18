// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/folder_hints.h"
#include <cassert>
int main(){
    using namespace folder_hints;
    auto lp=parse(L"Pink Floyd - The Dark Side of the Moon (1973) [Japan First Press] [Vinyl 24-96]");
    assert(lp.artist==L"Pink Floyd" && lp.album==L"The Dark Side of the Moon");
    assert(lp.summary()==L"1973   ·   Japan   ·   First press   ·   Vinyl   ·   24-bit / 96 kHz");
    auto cd=parse(L"Björk - 1995 - Post [uK 1st pressing] [CD 16-bit 44.1 kHz] [FLAC]");
    assert(cd.artist==L"Björk" && cd.album==L"Post" && cd.year.value==L"1995");
    assert(cd.country.value==L"UK" && cd.medium.value==L"CD" && cd.audio.value==L"16-bit / 44.1 kHz");
    assert(parse(L"Band - Album - SACD - 24bit 88200Hz").audio.value==L"24-bit / 88.2 kHz");
    assert(parse(L"Record [JP] [US] [CD] [Vinyl] (1990) (2020) [16-44.1] [24-96]").summary().empty());
    assert(parse(L"Japan - 1984 (Us and Them)").summary().empty());
    assert(parse(L"Japan - Vinyl").medium.value.empty());
    assert(parse(L"Band - 1984").year.value.empty());
    assert(parse(L"[24-96]").medium.value.empty());
    assert(parse(L"[24-97]").audio.value.empty());
    assert(parse(L"Record [SACD]").medium.value==L"SACD");
    assert(parse(L"Artist - Title [Vinyl)").album.empty());
    assert(parse(L"Bearer secret - Record [US]").artist.empty());
    assert(parse(L"User - token=private [CD]").album.empty());
    assert(parse(wstring(256,L'a')+L" [US]").summary().empty());
    assert(server_summary(L"private [JP]/Band - Record [SACD]/song [US].flac")==L"SACD");
    assert(server_summary(L"music\\Album [Vinyl 24-96]\\x.flac")==L"Vinyl   ·   24-bit / 96 kHz");
    assert(server_summary(L"https://host/Album [CD]/file.flac").empty());
    assert(server_summary(L"artist/album [CD]/a?token=b").empty());
    assert(server_summary(L"file [CD].flac").empty());
}
