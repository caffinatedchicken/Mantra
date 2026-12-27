// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/story_suggest.h"
#include <assert.h>
#include <stdio.h>

#define LEN(a) (sizeof(a)/sizeof((a)[0]))
#define SEG(sec,text) {(sec)*1000u,(sec)*1000u+5000u,text}
#define CITY "market, street, square, crowd"
#define FOREST "forest, trees, leaves, birds"
#define STORM "snow, blizzard, storm, frost"
#define TAVERN "tavern, ale, tankard, innkeeper"

static const StorySegment journey[]={
    SEG(0,CITY),SEG(20,CITY),SEG(40,CITY),SEG(60,CITY),
    SEG(80,CITY),SEG(100,CITY),SEG(120,CITY),SEG(140,CITY),
    SEG(180,FOREST),SEG(200,FOREST),SEG(220,FOREST),SEG(240,FOREST),
    SEG(260,FOREST),SEG(280,FOREST),SEG(300,FOREST),SEG(320,FOREST),
    SEG(360,STORM),SEG(380,STORM),SEG(400,STORM),SEG(420,STORM)
};
static const StorySegment danish[]={
    SEG(0,"MARKED, GADE, TORV, MENNESKEMÆNGDE"),SEG(20,"Marked, gaden, torvet, menneskemængden"),
    SEG(40,"Markedet gade torv menneskemængde"),SEG(60,"byen marked, gade, torv"),
    SEG(180,"SKOV — TRÆER, BLADE, FUGLE"),SEG(200,"skov, træerne, blade, fuglene"),
    SEG(220,"skoven træer blade fugle"),SEG(240,"skov, træer, blade, fugle"),
    SEG(360,"SNE, SNESTORM, STORM, FROST"),SEG(380,"sneen, snestormen, stormen, frostvejr"),
    SEG(400,"sne, snestorm, storm, frost"),SEG(420,"sne, snestorm, storm, frost")
};
static unsigned delta(unsigned a,unsigned b){return a>b?a-b:b-a;}
static void check_journey(const StorySegment *s,size_t count){
    StoryProposal p[8],again[8];
    assert(story_suggest(s,count,450000,NULL,0,NULL,p,LEN(p))==3);
    const int places[]={WP_VILLAGE,WP_FOREST,WP_PASS};
    const unsigned times[]={0,180000,360000};
    for(size_t i=0;i<LEN(places);i++){
        assert(p[i].place==places[i] && delta(p[i].ms,times[i])<=15000);
        assert(p[i].confidence>=60 && p[i].confidence<=100);
        for(int j=0;j<ST_SUGGEST_EVIDENCE;j++)assert(p[i].evidence[j][0]);
    }
    assert(story_suggest(s,count,450000,NULL,0,NULL,again,LEN(again))==3);
    assert(!memcmp(p,again,3*sizeof(*p)));
}
int main(void){
    StoryProposal p[8];
    check_journey(journey,LEN(journey));
    check_journey(danish,LEN(danish));
    assert(story_suggest(danish,LEN(danish),450000,NULL,0,NULL,p,LEN(p))==3);
    assert(!strcmp(p[1].evidence[1],"træer"));

    // One line, even with many keywords, is not a scene. A long caption is
    // counted once by its start, and a single word repeated is not diversity.
    const StorySegment single[]={{20000,210000,FOREST}};
    const StorySegment repeated[]={SEG(0,"forest forest forest"),SEG(20,"forest woods skoven"),SEG(40,"forest")};
    const StorySegment low[]={SEG(0,"the market"),SEG(20,"the street"),SEG(40,"a road")};
    const StorySegment substrings[]={SEG(0,"marketplace streetwise squarespace crowdfunding"),
        SEG(20,"marketplace streetwise squarespace crowdfunding"),SEG(40,"marketplace streetwise squarespace crowdfunding")};
    const StorySegment same_time[]={SEG(0,CITY),SEG(0,CITY),SEG(0,CITY)};
    assert(!story_suggest(single,LEN(single),240000,NULL,0,NULL,p,LEN(p)));
    assert(!story_suggest(repeated,LEN(repeated),120000,NULL,0,NULL,p,LEN(p)));
    assert(!story_suggest(low,LEN(low),120000,NULL,0,NULL,p,LEN(p)));
    assert(!story_suggest(substrings,LEN(substrings),120000,NULL,0,NULL,p,LEN(p)));
    assert(!story_suggest(same_time,LEN(same_time),120000,NULL,0,NULL,p,LEN(p)));

    // An ambiguous alternation in adjacent 15s buckets stays silent.
    const StorySegment alternating[]={
        SEG(0,"market street square crowd"),SEG(15,"forest trees leaves birds"),
        SEG(30,"market street square crowd"),SEG(45,"forest trees leaves birds"),
        SEG(60,"market street square crowd"),SEG(75,"forest trees leaves birds"),
        SEG(90,"market street square crowd"),SEG(105,"forest trees leaves birds"),
        SEG(120,"market street square crowd"),SEG(135,"forest trees leaves birds")
    };
    assert(!story_suggest(alternating,LEN(alternating),150000,NULL,0,NULL,p,LEN(p)));

    // Talk about a forest and a storm while staying in a well-supported tavern.
    const StorySegment talk[]={
        SEG(0,TAVERN),SEG(20,TAVERN " forest"),SEG(40,TAVERN " " STORM),
        SEG(60,TAVERN " " STORM),SEG(80,TAVERN " " STORM),
        SEG(100,TAVERN),SEG(120,TAVERN " forest"),SEG(140,TAVERN)
    };
    assert(story_suggest(talk,LEN(talk),180000,NULL,0,NULL,p,LEN(p))==1);
    assert(p[0].place==WP_TAVERN && p[0].ms==0);

    // One winning window alone cannot become a scene. Both windows must
    // independently pass the diversity, span, confidence and margin checks.
    const StorySegment one_window[]={SEG(0,CITY),SEG(15,"square"),SEG(29,"crowd")};
    assert(!story_suggest(one_window,LEN(one_window),90000,NULL,0,NULL,p,LEN(p)));

    // A genuine short detour does not immediately switch our soundtrack.
    const StorySegment detour[]={
        SEG(0,CITY),SEG(20,CITY),SEG(40,CITY),
        SEG(60,FOREST),SEG(80,FOREST),SEG(100,FOREST),
        SEG(120,CITY),SEG(140,CITY),SEG(160,CITY),
        SEG(180,CITY),SEG(200,CITY),SEG(220,CITY)
    };
    int n=story_suggest(detour,LEN(detour),240000,NULL,0,NULL,p,LEN(p));
    assert(n==1 && p[0].place==WP_VILLAGE);

    // Cue protection is inclusive at 30s and doesn't emit a later duplicate
    // of the same suppressed scene. The caller's snapshot stays untouched.
    const unsigned existing[]={30000,210000};
    assert(story_suggest(journey,LEN(journey),450000,existing,LEN(existing),NULL,p,LEN(p))==1);
    assert(p[0].place==WP_PASS && existing[0]==30000 && existing[1]==210000);
    const unsigned beyond[]={30001,210001};
    assert(story_suggest(journey,LEN(journey),450000,beyond,LEN(beyond),NULL,p,LEN(p))==3);
    assert(story_suggest(journey,LEN(journey),450000,NULL,0,NULL,p,1)==1);
    assert(p[0].place==WP_VILLAGE);

    // Strict options/validation and no writes on malformed input.
    StorySuggestOptions o=story_suggest_defaults();
    assert(o.window_ms==60000 && o.step_ms==15000 && o.min_scene_ms==120000);
    o.score_margin=1000;
    assert(!story_suggest(journey,LEN(journey),450000,NULL,0,&o,p,LEN(p)));
    o=story_suggest_defaults();o.min_confidence=100;
    const StorySegment weak[]={SEG(0,"market street square"),SEG(20,"street"),SEG(40,"square"),SEG(60,"street")};
    assert(!story_suggest(weak,LEN(weak),120000,NULL,0,&o,p,LEN(p)));
    o.step_ms=0;
    assert(story_suggest(journey,LEN(journey),450000,NULL,0,&o,p,LEN(p))==-1);
    const StorySegment unsorted[]={SEG(20,CITY),SEG(10,CITY)};
    assert(story_suggest(unsorted,LEN(unsorted),120000,NULL,0,NULL,p,LEN(p))==-1);
    assert(!story_suggest(NULL,0,0,NULL,0,NULL,NULL,0));
    assert(story_suggest(journey,LEN(journey),1,NULL,0,NULL,p,LEN(p))==-1);
    const StorySegment bad_utf8[]={SEG(0,"\xc0\xafmarket streetwise"),SEG(20,"\xffmarket streetwise"),SEG(40,"\xffmarket streetwise")};
    assert(!story_suggest(bad_utf8,LEN(bad_utf8),120000,NULL,0,NULL,p,LEN(p)));

    puts("PASS Story suggestions: EN/DA timeline, abstention, weather fallback, hysteresis, hand cues and bounds");
}
