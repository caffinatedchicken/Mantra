// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "world.h"
#include "scene_clip.h"
#include <stdlib.h>

// Source milliseconds. IDs point to the shared, local catalogue, never a path.
enum { ST_CUES=128, ST_TRACKS=256, ST_MOODS=6, ST_STYLES=5, ST_LIMIT=256*1024*1024 };
typedef struct { int place,mood,energy,style; } StoryTags;
typedef struct { unsigned ms; StoryTags tags; int music,bed; } StoryCue;
typedef struct StoryTrack {
    int id,bed,uses;
    unsigned frames;
    StoryTags tags;
    wchar_t name[CLIP_NAME];
    char hash[65];
} StoryTrack;
typedef struct { int enabled,music,bed,duck,threshold; } StoryLevels;
typedef struct { StoryCue cues[ST_CUES]; int count; StoryLevels levels; } StoryTimeline;
typedef struct { StoryTrack tracks[ST_TRACKS]; int count; } StoryCatalog;
static int story_tags_valid(StoryTags t){
    return (unsigned)t.place<WP_COUNT && (unsigned)t.mood<ST_MOODS &&
           (unsigned)t.style<ST_STYLES && (unsigned)t.energy<=100;
}
static int story_row(const StoryTimeline *s,unsigned ms){
    int lo=0,hi=s->count;
    while(lo<hi){
        int mid=(lo+hi)/2;
        if(s->cues[mid].ms<=ms)lo=mid+1;else hi=mid;
    }
    return lo-1;
}
static int story_put(StoryTimeline *s,StoryCue cue,unsigned duration){
    if(cue.ms>=duration || !story_tags_valid(cue.tags) || cue.music<0 || cue.bed<0)return -1;
    int i=story_row(s,cue.ms);
    if(i<0 || s->cues[i].ms!=cue.ms){
        if(s->count>=ST_CUES)return -1;
        ++i;
        memmove(s->cues+i+1,s->cues+i,(s->count-i)*sizeof(cue));
        s->count++;
    }
    s->cues[i]=cue;return i;
}
static int story_find(const StoryCatalog *c,int id){
    if(id)for(int i=0;i<c->count;i++)if(c->tracks[i].id==id)return i;
    return -1;
}
static int story_family(int p){
    switch(p){
    case WP_FOREST:case WP_WALK:case WP_PASS:case WP_RIVER:return 1;
    case WP_CRYPT:case WP_HORROR:case WP_TEMPLE:return 2;
    case WP_TAVERN:case WP_VILLAGE:return 3;
    default:return 10+p;
    }
}
// Tags are controlled categories. Different environments may share a family.
static int story_match(const StoryCatalog *c,StoryTags q,unsigned span,int previous,int threshold,int *score){
    int best=0;*score=0;
    for(int i=0;i<c->count;i++){
        const StoryTrack *t=&c->tracks[i];
        if(t->bed)continue;
        uint64_t need=span?48ULL*span:1;
        int n=(t->tags.mood==q.mood?33:0)+(t->tags.style==q.style?15:0)
            +22-abs(t->tags.energy-q.energy)*22/100
            +(t->tags.place==q.place?20:story_family(t->tags.place)==story_family(q.place)?14:0)
            +(t->frames>=need?10:(int)(10ULL*t->frames/need));
        if(t->id==previous)n-=12;
        if(n>*score){*score=n;best=t->id;}
    }
    return *score>=threshold?best:0;
}
#ifdef _WIN32
#ifdef __cplusplus
extern "C" {
#endif
int story_read(const WCHAR *identity,unsigned duration,StoryCatalog *catalog,StoryTimeline *out);
int story_write(const WCHAR *identity,unsigned duration,const StoryTimeline *s);
int story_register(const StoryTrack *track);
int story_decode(const StoryTrack *track,SceneClip *out);
#ifdef __cplusplus
}
#endif
#endif
