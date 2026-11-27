// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>
#include <sstream>
inline std::vector<std::wstring> search_terms(const std::wstring &text){
    std::wistringstream input(text);
    std::vector<std::wstring> terms;
    for(std::wstring word;input>>word;)terms.push_back(word);
    return terms;
}
template<class Contains>
bool matches_album(const std::wstring &label,const std::vector<std::wstring> &terms,Contains contains){
    for(const auto &word:terms)if(!contains(label,word))return false;
    return true;
}
