// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cwchar>
#include <string>

inline std::wstring rabbit_quality(unsigned bits,unsigned rate,bool mp3,unsigned kbps=0){
    if(mp3)return kbps?L"MP3 / "+std::to_wstring(kbps)+L" kbps":L"MP3";
    if(!bits && !rate)return L"Unknown";
    std::wstring label;
    if(bits)label=std::to_wstring(bits)+L"-bit";
    if(rate){
        wchar_t value[40];std::swprintf(value,40,L"%g kHz",rate/1000.0);
        if(bits)label+=L" / ";
        label+=value;
    }
    return label;
}
