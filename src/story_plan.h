// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "story.h"
typedef struct {
    StoryTimeline timeline;
    StoryCatalog catalog;
    SceneClip clips[ST_TRACKS];
    int index[ST_CUES][2],loaded,missing;
    unsigned generation;
} StoryPlan;
typedef int (*StoryReader)(const StoryTrack *,SceneClip *);

// Worker only. Each referenced asset is decoded at most once per preparation.
// Missing, oversized or changed files are silent, independently of other layers.
static void story_prepare(StoryPlan *p,StoryReader read_clip){
    unsigned remaining=ST_LIMIT;
    int seen[ST_TRACKS]={0};
    for(int i=0;i<p->timeline.count;i++){
        StoryCue q=p->timeline.cues[i];
        for(int k=0;k<2;k++){
            int id=k?q.bed:q.music;
            int idx=story_find(&p->catalog,id);
            p->index[i][k]=-1;
            if(!id)continue;
            if(idx<0 || p->catalog.tracks[idx].bed!=k){p->missing++;continue;}
            if(!seen[idx]){
                seen[idx]=1;
                StoryTrack *t=&p->catalog.tracks[idx];
                if(t->frames<=remaining/4 && read_clip(t,p->clips+idx)){
                    remaining-=t->frames*4;p->loaded++;
                }else p->missing++;
            }
            if(p->clips[idx].pcm)p->index[i][k]=idx;
        }
    }
}
static void story_free(StoryPlan *p){
    if(!p)return;
    for(int i=0;i<p->catalog.count;i++)free(p->clips[i].pcm);
    free(p);
}
