// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "soundscape_dsp.h"
#include "story_plan.h"
#include "book_timeline.h"

typedef struct {int index;SceneClipCursor cursor;} StoryLane;
typedef struct {
    StoryLane current,previous;
    unsigned fade;
} StoryBus;
typedef struct {
    unsigned generation,serial,hold;
    int row;
    double gate,volume[2];
    StoryBus bus[2];
    WorldMix world;
    WorldState room;
} StoryDSP;
enum {ST_FADE=CLIP_RATE*2};

static void story_change(StoryDSP *s,const StoryPlan *plan,int row,unsigned ms,unsigned speed){
    s->row=row;
    WorldMix w={0};
    world_enable(&w);
    if(row>=0)world_profile(&w,plan->timeline.cues[row].tags.place,100);
    s->world=w;
    wf_target(&s->room,&s->world);
    for(int k=0;k<2;k++){
        StoryBus *b=s->bus+k;
        int idx=row<0?-1:plan->index[row][k];
        if(idx==b->current.index)continue;
        b->previous=b->current;
        b->fade=ST_FADE;
        b->current=(StoryLane){idx,{0}};
        if(idx<0)continue;
        unsigned length=plan->clips[idx].frames;
        unsigned overlap=length/2<CLIP_RATE?length/2:CLIP_RATE;
        // A shared bed across successive cues is one continuous performance.
        int first=row;
        while(first>0 && plan->index[first-1][k]==idx)first--;
        uint64_t frame=(uint64_t)(ms-plan->timeline.cues[first].ms)*CLIP_RATE/(10*speed);
        if(frame>=length)frame=overlap+(frame-length)%(length-overlap);
        b->current.cursor=(SceneClipCursor){(unsigned)frame,overlap};
    }
}
static void story_sample(const StoryPlan *plan,StoryBus *b,double pair[2]){
    double old[2]={0};
    if(b->current.index>=0)clip_next(&b->current.cursor,plan->clips+b->current.index,CLIP_RATE,pair);
    if(!b->fade)return;
    if(b->previous.index>=0)clip_next(&b->previous.cursor,plan->clips+b->previous.index,CLIP_RATE,old);
    double a=(double)b->fade--/ST_FADE;
    a=a*a*(3-2*a);
    for(int k=0;k<2;k++)pair[k]+=(old[k]-pair[k])*a;
}
// Called only for real narration frames, after Voice EQ and the narrator gain.
// The original music output and independent Soundscapes stream never enter here.
static void story_mix(StoryDSP *s,const StoryPlan *plan,StoryLevels levels,int16_t *out,unsigned frames,
                      unsigned serial,unsigned base,uint64_t played,unsigned speed){
    if(!plan || !levels.enabled || !plan->timeline.count || !speed)return;
    if(s->generation!=plan->generation || s->serial!=serial){
        memset(s,0,sizeof(*s));s->generation=plan->generation;s->serial=serial;
        s->room.seed=317;s->row=-1;s->gate=1;
        s->bus[0].current.index=s->bus[1].current.index=-1;
    }
    const StoryTimeline *tl=&plan->timeline;
    unsigned ms=base+book_elapsed(played,CLIP_RATE,speed);
    int row=story_row(tl,ms);
    if(row!=s->row)story_change(s,plan,row,ms,speed);
    for(unsigned i=0;i<frames;i++,out+=2){
        if(row+1<tl->count && base+book_elapsed(played+i,CLIP_RATE,speed)>=tl->cues[row+1].ms){
            ++row;story_change(s,plan,row,tl->cues[row].ms,speed);
        }
        if(row<0)continue;
        if(abs((int)out[0])>300 || abs((int)out[1])>300)s->hold=CLIP_RATE*32/100;
        else if(s->hold)s->hold--;
        double target=s->hold?1-levels.duck*.01:1;
        s->gate+=(target-s->gate)*(target<s->gate?.0015:.000055);
        s->volume[0]+=(levels.music*.01-s->volume[0])*.001;
        s->volume[1]+=(levels.bed*.01-s->volume[1])*.001;
        double music[2]={0},bed[2]={0},world[2]={0};
        story_sample(plan,s->bus,music);story_sample(plan,s->bus+1,bed);
        wf_render(&s->room,&s->world,world);
        double layer[2],limit=1;
        for(int k=0;k<2;k++){
            double extra=32767*s->gate*(music[k]*s->volume[0]+(bed[k]+.12*world[k])*s->volume[1]);
            layer[k]=extra;
            // Spend only the remaining headroom. Never attenuate the narrator.
            if(extra>0)limit=fmin(limit,(32767-out[k])/extra);
            if(extra<0)limit=fmin(limit,(-32768-out[k])/extra);
        }
        for(int k=0;k<2;k++)out[k]=(int16_t)(out[k]+(int)(layer[k]*limit));
    }
}
