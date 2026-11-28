// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wchar.h>
static const wchar_t *track_caption(const wchar_t *path){
    const wchar_t *leaf=wcsrchr(path,L'\\');
    leaf=leaf?leaf+1:path;
    if(wcsncmp(path,L"nav://",6))return leaf;
    size_t digits=wcsspn(leaf,L"0123456789");
    if(wcsncmp(leaf+digits,L" · ",3))return leaf;
    while(digits>2 && *leaf==L'0'){++leaf;--digits;}
    return leaf;
}
