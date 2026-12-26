// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/story_mix.h"
#include <assert.h>
#include <stdio.h>
static StoryDSP dsp,copy;
static int reads;
static int load(const StoryTrack *t,SceneClip *out){
    reads++;
    if(t->id==3)return 0;
    out->frames=t->frames;out->pcm=malloc(t->frames*4);
    for(unsigned i=0;i<t->frames*2;i++)out->pcm[i]=t->id==1?22000:-22000;
    return 1;
}
static int16_t block[2*CLIP_RATE*5],other[2*CLIP_RATE*5];
int main(void){
    StoryPlan *p=calloc(1,sizeof(*p));
    StoryTimeline *s=&p->timeline;
    p->generation=1;
    StoryTags quiet={WP_SILENCE,0,40,0};
    assert(story_put(s,(StoryCue){4000,quiet,2,0},12000)==0);
    assert(story_put(s,(StoryCue){1000,quiet,1,0},12000)==0);
    assert(story_put(s,(StoryCue){9000,quiet,0,0},12000)==2);
    assert(story_put(s,(StoryCue){9500,quiet,1,3},12000)==3);
    assert(story_put(s,(StoryCue){12000,quiet,1,0},12000)<0);
    assert(story_put(s,(StoryCue){9000,quiet,0,0},12000)==2 && s->count==4);
    assert(story_row(s,999)==-1 && story_row(s,1000)==0 && story_row(s,4000)==1);
    p->catalog.count=3;
    for(int i=0;i<3;i++)p->catalog.tracks[i]=(StoryTrack){i+1,i==2,0,CLIP_RATE*4,quiet};
    story_prepare(p,load);
    assert(reads==3 && p->loaded==2 && p->missing==1 && p->index[3][1]<0);
    StoryLevels l={1,100,100,75,70};
    story_mix(&dsp,p,l,block,5*CLIP_RATE,1,0,0,100);
    assert(!block[2*47999] && block[2*150000]>21000);
    assert(block[2*192000]>21000 && block[2*230000]>0 && block[2*230000]<10000);
    for(int i=0;i<5*CLIP_RATE;i+=480)
        story_mix(&copy,p,l,other+2*i,480,1,0,i,100);
    assert(!memcmp(block,other,sizeof(block)));
    memset(block,0,sizeof(block));
    story_mix(&dsp,p,l,block,CLIP_RATE,2,0,0,200);
    assert(!block[2*23999] && block[2*47999]>0 && dsp.bus[0].current.cursor.pos==24000);
    memset(block,0,sizeof(block));
    story_mix(&dsp,p,l,block,100,3,2000,0,100);
    assert(dsp.row==0 && dsp.bus[0].current.cursor.pos==48100);
    memset(block,0,sizeof(block));
    story_mix(&dsp,p,l,block,100,4,9200,0,100);
    assert(dsp.row==2 && !block[0] && !block[199]);
    for(int i=0;i<CLIP_RATE*6;i++)block[i]=30000;
    story_mix(&dsp,p,l,block,CLIP_RATE*3,5,1000,0,100);
    assert(dsp.gate<.26 && block[200000]>=30000 && block[200000]<=32767);
    for(int i=0;i<CLIP_RATE*4;i++)block[i]=-32000;
    story_mix(&dsp,p,l,block,CLIP_RATE*2,6,4000,0,100);
    assert(block[190000]<=-32000);
    l.enabled=0;memcpy(other,block,sizeof(block));
    story_mix(&dsp,p,l,block,CLIP_RATE,7,0,0,100);
    assert(!memcmp(block,other,sizeof(block)));
    l.enabled=1;s->cues[2].tags.place=WP_FOREST;
    story_mix(&dsp,p,l,block,1,8,9000,0,100);
    assert(dsp.world.layer[0].kind==W_FOREST);
    story_free(p);
    puts("PASS Story Engine source clock, seek, offline reuse, missing clip, ducking, fades, bypass and headroom");
}
