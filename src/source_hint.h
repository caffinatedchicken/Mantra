/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <wctype.h>
enum { SOURCE_UNKNOWN,SOURCE_CD,SOURCE_VINYL };
static int medium_words(const wchar_t *s){
    int cd=0,vinyl=0;
    while(*s){
        while(*s && !iswalnum(*s))++s;
        const wchar_t *start=s;
        while(iswalnum(*s))++s;
        size_t n=s-start;
        if(n==2 && towlower(start[0])==L'c' && towlower(start[1])==L'd')cd=1;
        if(n==5 && towlower(start[0])==L'v' && towlower(start[1])==L'i' &&
           towlower(start[2])==L'n' && towlower(start[3])==L'y' && towlower(start[4])==L'l')vinyl=1;
    }
    return cd==vinyl ? SOURCE_UNKNOWN : cd?SOURCE_CD:SOURCE_VINYL;
}
