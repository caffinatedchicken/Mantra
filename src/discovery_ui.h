/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <time.h>
#include "listening_api.h"
#define PROFILE_KEY L"Software\\MANTRA\\Phase1\\RouletteProfiles"
static const wchar_t *mode_names[]={L"Classic Random",L"Never Played",L"Rarely Played",L"Forgotten Favourites",L"Rediscover Artists",L"Rediscover Decades",L"High Resolution",L"Vinyl Editions",L"Complete Albums",L"Surprise Me"};
static const wchar_t *library_names[]={L"Any library",L"Local",L"Ampache",L"Navidrome"};
static const wchar_t *medium_names[]={L"Any medium",L"CD",L"Vinyl",L"SACD",L"Unknown"};
static const wchar_t *period_names[]={L"Any time",L"24 hours",L"7 days",L"30 days",L"90 days",L"One year"};
static const int periods[]={0,1,7,30,90,365};
typedef struct {
    DWORD version;int mode,library,medium,played,drawn;
    wchar_t genre[512],field[12][128];
} RouletteProfile;
static RouletteProfile profile={1};
static const wchar_t *field_names[]={L"Artist",L"Subgenre",L"Exclude artist",L"Exclude album",L"Year",L"Decade (e.g. 1980)",L"Bits per sample",L"Sample rate (Hz)",L"Minimum plays",L"Maximum plays",L"Played since (YYYY-MM-DD)",L"Played through (YYYY-MM-DD)"};
static void choose(HWND h,int id,const wchar_t **names,size_t n,int which){
    for(size_t i=0;i<n;i++)SendDlgItemMessageW(h,id,CB_ADDSTRING,0,(LPARAM)names[i]);
    SendDlgItemMessageW(h,id,CB_SETCURSEL,which,0);
}
static int selection(HWND h,int id){return (int)SendDlgItemMessageW(h,id,CB_GETCURSEL,0,0);}
static BOOL read_profile(const wchar_t *key,const wchar_t *name,RouletteProfile *dest){
    RouletteProfile p;DWORD bytes=sizeof(p);
    if(RegGetValueW(HKEY_CURRENT_USER,key,name,RRF_RT_REG_BINARY,NULL,&p,&bytes) || bytes!=sizeof(p) || p.version!=1 ||
       p.mode<0 || p.mode>=10 || p.library<0 || p.library>=4 || p.medium<0 || p.medium>=5 ||
       p.played<0 || p.played>=6 || p.drawn<0 || p.drawn>=6 || p.genre[511])return FALSE;
    for(int i=0;i<12;i++)if(p.field[i][127])return FALSE;
    *dest=p;return TRUE;
}
static void fill_profile(HWND h,const RouletteProfile *p){
    int selected[]={p->mode,p->library,p->medium,p->played,p->drawn};
    for(int i=0;i<5;i++)SendDlgItemMessageW(h,5101+i,CB_SETCURSEL,selected[i],0);
    for(int i=0;i<12;i++)SetDlgItemTextW(h,5110+i,p->field[i]);
}
static int discovery_number(const wchar_t *s,int blank){
    if(!*s)return blank;
    wchar_t *end;long n=wcstol(s,&end,10);return *end || n<0 || n>10000000?-2:(int)n;
}
static int64_t discovery_date(const wchar_t *s,int end){
    if(!*s)return 0;
    int y,m,d;wchar_t rest;
    if(wcslen(s)!=10 || swscanf(s,L"%4d-%2d-%2d%c",&y,&m,&d,&rest)!=3 || y<1970 || y>2999 || m<1 || m>12 || d<1 || d>31)return -1;
    struct tm tm={0};tm.tm_year=y-1900;tm.tm_mon=m-1;tm.tm_mday=d;tm.tm_isdst=-1;
    tm.tm_hour=end?23:0;tm.tm_min=tm.tm_sec=end?59:0;
    time_t t=mktime(&tm);return tm.tm_mday==d?(int64_t)t:-1;
}
static BOOL make_filter(const RouletteProfile *p,DiscoveryFilter *f,int64_t now){
    static char words[4][512];memset(f,0,sizeof(*f));f->genre=-1;
    f->mode=p->mode;f->library=p->library;f->medium=p->medium;
    if(p->played)f->exclude_played_since=now-(int64_t)periods[p->played]*86400;
    if(p->drawn)f->exclude_drawn_since=now-(int64_t)periods[p->drawn]*86400;
    for(int i=0;i<4;i++)if(!WideCharToMultiByte(CP_UTF8,0,p->field[i],-1,words[i],512,NULL,NULL))return FALSE;
    f->artist=words[0];f->subgenre=words[1];f->exclude_artist=words[2];f->exclude_album=words[3];
    int *values[]={&f->year,&f->decade,&f->bits,&f->rate,&f->min_count,&f->max_count};
    for(int i=0;i<6;i++)if((*values[i]=discovery_number(p->field[4+i],i==5?-1:0))< -1)return FALSE;
    if((f->decade && f->decade%10) || (f->max_count>=0 && f->min_count>f->max_count))return FALSE;
    f->played_after=discovery_date(p->field[10],0);f->played_before=discovery_date(p->field[11],1);
    return f->played_after>=0 && f->played_before>=0 && (!f->played_before || f->played_after<=f->played_before);
}
static BOOL edit_profile(HWND h,RouletteProfile *p){
    p->mode=selection(h,5101);p->library=selection(h,5102);p->medium=selection(h,5103);
    p->played=selection(h,5104);p->drawn=selection(h,5105);
    for(int i=0;i<12;i++)GetDlgItemTextW(h,5110+i,p->field[i],128);
    DiscoveryFilter f;
    if(make_filter(p,&f,time(NULL)))return TRUE;
    MessageBoxW(h,L"Check the dates, numeric limits and decade. Minimums must fit the maximums.",L"Roulette filters",MB_OK);return FALSE;
}
static void append_history(const wchar_t *text,void *ctx){SendDlgItemMessageW((HWND)ctx,5161,LB_ADDSTRING,0,(LPARAM)text);}
static INT_PTR CALLBACK history_dialog(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_INITDIALOG){theme_dialog(h);if(!listening_inspect(append_history,h))SetWindowTextW(h,L"Listening history unavailable");return TRUE;}
    if(m==WM_CLOSE || (m==WM_COMMAND && (LOWORD(w)==IDOK || LOWORD(w)==IDCANCEL))){EndDialog(h,0);return TRUE;}return FALSE;
}
static INT_PTR CALLBACK discovery_dialog(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==WM_INITDIALOG){
        theme_dialog(h);
        choose(h,5101,mode_names,10,profile.mode);choose(h,5102,library_names,4,profile.library);
        choose(h,5103,medium_names,5,profile.medium);choose(h,5104,period_names,6,profile.played);choose(h,5105,period_names,6,profile.drawn);
        for(int i=0;i<12;i++)SendDlgItemMessageW(h,5110+i,EM_SETLIMITTEXT,127,0);
        fill_profile(h,&profile);
        CheckDlgButton(h,5130,listening_enabled()?BST_CHECKED:BST_UNCHECKED);
        HKEY key;
        if(!RegOpenKeyExW(HKEY_CURRENT_USER,PROFILE_KEY,0,KEY_QUERY_VALUE,&key)){
            for(DWORD i=0;;i++){wchar_t name[128];DWORD n=128;LONG rc=RegEnumValueW(key,i,name,&n,NULL,NULL,NULL,NULL);
                if(rc==ERROR_MORE_DATA)continue;if(rc)break;SendDlgItemMessageW(h,5134,CB_ADDSTRING,0,(LPARAM)name);}
            RegCloseKey(key);
        }
        SendDlgItemMessageW(h,5134,CB_LIMITTEXT,100,0);return TRUE;
    }
    if(m==WM_CLOSE || (m==WM_COMMAND && LOWORD(w)==IDCANCEL)){EndDialog(h,IDCANCEL);return TRUE;}
    if(m!=WM_COMMAND)return FALSE;
    int id=LOWORD(w);
    if(id==5130){
        if(!listening_enable(IsDlgButtonChecked(h,5130)==BST_CHECKED)){
            CheckDlgButton(h,5130,listening_enabled()?BST_CHECKED:BST_UNCHECKED);
            MessageBoxW(h,L"Could not change history settings.",L"Listening history",MB_OK);
        }
    }else if(id==5131)DialogBoxW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(5160),h,history_dialog);
    else if(id==5132){
        if(MessageBoxW(h,L"Erase all play counts, favourites and Roulette selections?",L"Clear local history",MB_YESNO|MB_DEFBUTTON2)==IDYES && !listening_clear())
            MessageBoxW(h,L"Could not clear local history.",L"Listening history",MB_OK);
    }else if(id==5135 || id==5136 || id==IDOK){
        wchar_t name[128];GetDlgItemTextW(h,5134,name,128);RouletteProfile next=profile;
        if(id==5136){
            if(read_profile(PROFILE_KEY,name,&next)){fill_profile(h,&next);SetPropW(h,L"LoadedGenre",(HANDLE)1);
                SetDlgItemTextW(h,5137,next.genre);}
            else MessageBoxW(h,L"Select a saved profile.",L"Roulette",MB_OK);
            return TRUE;
        }
        if(GetPropW(h,L"LoadedGenre"))GetDlgItemTextW(h,5137,next.genre,512);
        if(!edit_profile(h,&next))return TRUE;
        if(id==5135){
            if(!*name || RegSetKeyValueW(HKEY_CURRENT_USER,PROFILE_KEY,name,REG_BINARY,&next,sizeof(next)))
                MessageBoxW(h,L"Enter a profile name and try again.",L"Roulette",MB_OK);
            else if(SendDlgItemMessageW(h,5134,CB_FINDSTRINGEXACT,-1,(LPARAM)name)==CB_ERR)SendDlgItemMessageW(h,5134,CB_ADDSTRING,0,(LPARAM)name);
        }else{profile=next;EndDialog(h,IDOK);}
    }else return FALSE;
    return TRUE;
}
