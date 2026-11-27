// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <fstream>
#include <iomanip>
#include <set>
#include <string>
#include <vector>
struct NavAlbum {std::string id,title,genre;};
struct NavCatalog {
    std::string url,user;
    std::vector<NavAlbum> albums;
};
static bool write_catalog(std::ostream &out,const NavCatalog &c){
    out<<"MANTRA-NAV-2\n"<<std::quoted(c.url)<<' '<<std::quoted(c.user)<<' '<<c.albums.size()<<'\n';
    for(auto &a:c.albums)out<<std::quoted(a.id)<<' '<<std::quoted(a.title)<<' '<<std::quoted(a.genre)<<'\n';
    return bool(out);
}
static bool read_catalog(std::istream &in,NavCatalog &c){
    NavCatalog parsed;std::string magic;size_t n;
    if(!std::getline(in,magic) || (magic!="MANTRA-NAV-1" && magic!="MANTRA-NAV-2") ||
       !(in>>std::quoted(parsed.url)>>std::quoted(parsed.user)>>n) || n>1000000)return false;
    for(size_t i=0;i<n;i++){
        NavAlbum a;
        if(!(in>>std::quoted(a.id)>>std::quoted(a.title)) || a.id.empty())return false;
        if(magic=="MANTRA-NAV-2" && !(in>>std::quoted(a.genre)))return false;
        parsed.albums.push_back(std::move(a));
    }
    in>>std::ws;if(!in.eof())return false;
    c=std::move(parsed);return true;
}
