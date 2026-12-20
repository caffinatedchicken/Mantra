/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "world.h"
#include <wctype.h>

enum { WF_RULES=128, WF_TEXT=8192, WF_PHRASE=48 };
typedef struct {wchar_t phrase[WF_PHRASE];int id,weight;unsigned ms;} WorldRule;
typedef struct {int count; WorldRule row[WF_RULES];} WorldRules;
typedef struct {int first,second,weight,blend;} WorldMatch;
static const wchar_t world_defaults[]=
    L"forest=Forest,90\r\nwoods=Forest,85\r\nskov=Forest,85\r\nskoven=Forest,85\r\n"
    L"haunted=Horror,62\r\nhjemsøgt=Horror,65\r\nlong walk=Walk,80\r\n"
    L"mountain pass=Mountain,90\r\nbjergpas=Mountain,90\r\n"
    L"crypt=Crypt,95\r\ncatacombs=Crypt,90\r\nkrypten=Crypt,95\r\n"
    L"tavern=Tavern,95\r\nkroen=Tavern,95\r\nocean=Ocean,90\r\nat sea=Ocean,95\r\n"
    L"supermarket=Supermarket,90\r\nsupermarked=Supermarket,90\r\n"
    L"spaceship=Starship,95\r\nstarship=Starship,95\r\ntemple=Temple,90\r\n"
    L"enchanted=Magic,66\r\nriver=River,85\r\nvillage=Village,80";
static int wf_word(wchar_t c){
    // Windows starts in the C locale. Keep Danish letters within words,
    // but accept typographic quotes and em dashes as title delimiters.
    return iswalnum(c) || (c>=192 && !(c>=0x2000 && c<=0x206f));
}
static wchar_t wf_fold(wchar_t c){
    if(c==L'Æ' || c==L'Ø' || c==L'Å')return c+32;
    return (wchar_t)towlower(c);
}
static int wf_equal(const wchar_t *s,const wchar_t *name,size_t n){
    if(wcslen(name)!=n)return 0;
    for(size_t i=0;i<n;i++)if(wf_fold(s[i])!=wf_fold(name[i]))return 0;
    return 1;
}
static int wf_contains(const wchar_t *text,const wchar_t *key){
    for(const wchar_t *s=text;*s;s++){
        if(s!=text && wf_word(s[-1]))continue;
        int n=0;
        while(key[n] && s[n] && wf_fold(key[n])==wf_fold(s[n]))n++;
        if(!key[n] && !wf_word(s[n]))return 1;
    }
    return 0;
}
static int wf_number(const wchar_t *s,size_t n){
    if(!n || n>3)return -1;
    int x=0;
    while(n--){if(*s<L'0' || *s>L'9')return -1;x=x*10+(*s++-L'0');}
    return x;
}
// Timelines are source times. Strict ordering makes backward seeks unambiguous.
static int wf_parse(WorldRules *r,const wchar_t *text,int timeline){
    r->count=0;
    for(const wchar_t *s=text;*s;){
        if(*s=='\r'||*s=='\n'){s++;continue;}
        size_t n=wcscspn(s,L"\r\n");
        if(n>128 || r->count>=WF_RULES)return 0;
        const wchar_t *eq=wmemchr(s,L'=',n);
        if(!eq || eq==s || eq-s>=WF_PHRASE)return 0;
        const wchar_t *end=s+n,*comma=wmemchr(eq+1,L',',end-eq-1);
        WorldRule row={0};
        row.weight=comma?wf_number(comma+1,end-comma-1):100;
        if(row.weight<1 || row.weight>100)return 0;
        for(;row.id<WP_COUNT;row.id++)
            if(wf_equal(eq+1,world_names[row.id],(comma?comma:end)-eq-1))break;
        if(row.id==WP_COUNT)return 0;
        if(timeline){
            int k=(int)(eq-s)-6;
            if(k<1 || k>3 || s[k]!=':' || s[k+3]!=':')return 0;
            int h=wf_number(s,k),m=wf_number(s+k+1,2),sec=wf_number(s+k+4,2);
            if(h<0 || h>168 || m<0 || m>59 || sec<0 || sec>59)return 0;
            row.ms=((h*60u+m)*60+sec)*1000;
            if(row.ms>604800000 || (r->count && row.ms<=r->row[r->count-1].ms))return 0;
        }else{
            if(!wf_word(*s) || !wf_word(eq[-1]))return 0;
            wmemcpy(row.phrase,s,eq-s);
        }
        r->row[r->count++]=row;
        s=end;
    }
    return 1;
}
static WorldMatch wf_match(const WorldRules *rules,const wchar_t *title){
    WorldMatch m={-1,-1,0,0};
    static const wchar_t *const uncertain[]={L"memories of",L"dream of",L"dreams of",L"leaving",
        L"escape from",L"away from",L"on the way to",L"if only",L"what if",L"minder om",L"på vej til"};
    for(unsigned i=0;i<sizeof(uncertain)/sizeof(*uncertain);i++)
        if(wf_contains(title,uncertain[i]))return m;
    int weights[WP_COUNT]={0};
    for(int i=0;i<rules->count;i++){
        const WorldRule *r=rules->row+i;
        if(wf_contains(title,r->phrase) && r->weight>weights[r->id])weights[r->id]=r->weight;
    }
    int hits=0;
    for(int id=0;id<WP_COUNT;id++){
        int w=weights[id];
        if(!w)continue;
        hits++;
        if(w>m.weight){m.second=m.first;m.blend=m.weight;m.first=id;m.weight=w;}
        else if(w>m.blend){m.second=id;m.blend=w;}
    }
    // A mood can colour a place but does not identify a location on its own.
    if(hits>2 || m.weight<70 || (hits>1 && m.second!=WP_HORROR && m.second!=WP_MAGIC &&
       m.first!=WP_HORROR && m.first!=WP_MAGIC && m.second!=WP_WALK && m.first!=WP_WALK))
        return (WorldMatch){-1,-1,0,0};
    return m;
}
static WorldMatch wf_time(const WorldRules *rules,unsigned pos){
    for(int i=rules->count-1;i>=0;i--){
        const WorldRule *r=rules->row+i;
        if(r->ms<=pos)return (WorldMatch){r->id,-1,r->weight,0};
    }
    return (WorldMatch){-1,-1,0,0};
}
