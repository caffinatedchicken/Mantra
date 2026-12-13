// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <wchar.h>
#include <wctype.h>

enum NowField { NOW_NONE, NOW_TITLE, NOW_ARTIST, NOW_ALBUM };

/* Clipboard actions accept a single display label, never a source locator. */
static int copyable_label(const wchar_t *s){
    if(!s || !*s || wcspbrk(s,L"\\=?") || wcsstr(s,L":/") || wcsstr(s,L"//"))return 0;
    for(const wchar_t *p=s;*p;++p){
        if(iswcntrl(*p))return 0;
        if(*p==L':' && (p==s+1 || p[1]!=L' '))return 0;
        if((p==s || iswspace(p[-1])) &&
           (!wcsncmp(p,L"Bearer ",7) || !wcsncmp(p,L"bearer ",7)))return 0;
    }
    return 1;
}
