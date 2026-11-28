// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <map>
#include <string>
#include <vector>
template<class Normalize>
static void index_rabbit_album(std::map<std::wstring,std::vector<int>> &artists,
                              const std::wstring &label,int edition,Normalize normalize){
    auto split=label.find(L" — ");
    if(split==std::wstring::npos)return;
    auto artist=normalize(label.substr(0,split));
    if(!artist.empty())artists[artist].push_back(edition);
}
