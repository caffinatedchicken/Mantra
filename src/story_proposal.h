// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "story.h"
#include "story_suggest.h"

static inline int story_discard_matches(unsigned ms,int place,const StoryProposal *p){
    return place==p->place && (ms>p->ms?ms-p->ms:p->ms-ms)<=ST_SUGGEST_CUE_RADIUS;
}
static inline int story_proposal_near(const StoryTimeline *s,unsigned ms){
    int i=story_row(s,ms);
    return (i>=0 && ms-s->cues[i].ms<=ST_SUGGEST_CUE_RADIUS) ||
           (i+1<s->count && s->cues[i+1].ms-ms<=ST_SUGGEST_CUE_RADIUS);
}
static inline StoryTags story_proposal_tags(const StoryTimeline *s,const StoryProposal *p){
    int i=story_row(s,p->ms);
    StoryTags t={p->place,0,50,0};if(i>=0){t=s->cues[i].tags;t.place=p->place;}return t;
}
typedef struct {int accepted,existing,full,invalid;} StoryAcceptResult;
// The caller supplies chronological proposals. Hidden/accepted/discarded rows
// are excluded. Copy the timeline first and persist only after explicit consent.
static inline StoryAcceptResult story_accept_proposals(StoryTimeline *s,unsigned duration,
    const StoryProposal *p,const unsigned char *hidden,size_t count,int threshold){
    StoryAcceptResult r={0};
    for(size_t i=0;i<count;i++){
        if((hidden && hidden[i]) || p[i].confidence<threshold)continue;
        if(p[i].ms>=duration || (unsigned)p[i].place>=WP_SILENCE){r.invalid++;continue;}
        if(story_proposal_near(s,p[i].ms)){r.existing++;continue;}
        if(s->count>=ST_CUES){r.full++;continue;}
        StoryCue q={p[i].ms,story_proposal_tags(s,p+i),0,0};
        if(story_put(s,q,duration)<0)r.invalid++;else r.accepted++;
    }
    return r;
}
#ifdef _WIN32
#ifdef __cplusplus
extern "C" {
#endif
int story_read_discards(const WCHAR *identity,unsigned duration,const StoryProposal *p,unsigned char *hidden,size_t count);
int story_write_discard(const WCHAR *identity,unsigned duration,unsigned ms,int place);
int story_clear_discards(const WCHAR *identity,unsigned duration);
#ifdef __cplusplus
}
#endif
#endif
