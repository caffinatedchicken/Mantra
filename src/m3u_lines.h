// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <istream>
#include <string>
template<class Accept> bool read_m3u_lines(std::istream &in,Accept accept){
    std::string line;bool first=true;
    while(std::getline(in,line)){
        if(first && line.compare(0,3,"\xef\xbb\xbf")==0)line.erase(0,3);
        first=false;
        if(!line.empty() && line.back()=='\r')line.pop_back();
        if(line.empty() || line.front()=='#')continue;
        if(line.find('\0')!=line.npos || line.size()>131068 || !accept(line))return false;
    }
    return in.eof() && !in.bad();
}
