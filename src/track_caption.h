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

#include <wctype.h>
static size_t caption_length(const wchar_t *title){
    const wchar_t *dot=wcsrchr(title,L'.');
    if(dot && dot!=title){
        const wchar_t *extensions[]={L".mp3",L".flac"};
        for(size_t i=0;i<2;i++){
            const wchar_t *a=dot,*b=extensions[i];
            while(*a && *b && towlower(*a)==(wint_t)*b){++a;++b;}
            if(!*a && !*b)return (size_t)(dot-title);
        }
    }
    return wcslen(title);
}
