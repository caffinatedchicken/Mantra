/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <wchar.h>
enum { CLIP_RATE=48000, CLIP_SECONDS=120, STORY_SECONDS=600, CLIP_NAME=49 };
typedef struct { int16_t *pcm; unsigned frames; } SceneClip;

static int clip_name_valid(const wchar_t *s){
    if(!*s || *s==' ')return 0;
    for(int i=0;i<CLIP_NAME;i++){
        if(!s[i])return s[i-1]!=' ' && s[i-1]!='.';
        if(s[i]<32 || wcschr(L"<>:\"/\\|?*",s[i]))return 0;
    }
    return 0;
}
// Accept seconds, MM:SS or HH:MM:SS. Do not pass user text to the encoder.
static int clip_seconds(const wchar_t *s){
    int total=0;
    for(int i=0;i<3;i++){
        int n=0,digits=0;
        while(*s>='0' && *s<='9'){
            if(++digits>5)return -1;
            n=n*10+(*s++-'0');
        }
        if(!digits || (i && (digits!=2 || n>=60)))return -1;
        total=total*60+n;
        if(total>86400)return -1;
        if(!*s)return total;
        if(*s++!=':')return -1;
    }
    return -1;
}
typedef struct { unsigned pos,overlap; } SceneClipCursor;
// Overlap the end with the beginning, then skip the already heard prefix.
// Latch the fade once per pass so a slider edit cannot move the playhead.
static void clip_next(SceneClipCursor *c,const SceneClip *clip,unsigned fade,double out[2]){
    unsigned frames=clip->frames;
    if(!c->pos || c->pos==c->overlap)
        c->overlap=fade>frames/2?frames/2:fade;
    unsigned remaining=frames-c->pos;
    double blend=remaining<c->overlap?1.0-(double)remaining/c->overlap:0;
    blend=blend*blend*(3-2*blend);
    for(unsigned k=0;k<2;k++){
        double v=clip->pcm[2*c->pos+k];
        if(blend)v+=blend*(clip->pcm[2*(c->overlap-remaining)+k]-v);
        out[k]=v/32768.0;
    }
    if(++c->pos==frames)c->pos=c->overlap;
}
#ifdef _WIN32
typedef struct {
    WCHAR source[MAX_PATH],error[200];
    int start,end;
    HANDLE cancel;
    SceneClip clip;
    BYTE *flac;
    DWORD size;
    struct StoryTrack *story;
} ClipImport;
#ifdef __cplusplus
extern "C" {
#endif
DWORD WINAPI clip_convert(void *context);
BOOL clip_library_load(const WCHAR *name,SceneClip *out);
BOOL clip_library_save(const WCHAR *name,ClipImport *input);
void clip_library_list(HWND combo);
#ifdef __cplusplus
}
#endif
#endif
