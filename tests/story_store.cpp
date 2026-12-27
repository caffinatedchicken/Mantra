// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/story_store.h"
#include <cassert>
#include <cstdio>
static bool decode(const char *s,wchar_t *d){
    return mbstowcs(d,s,CLIP_NAME)<CLIP_NAME;
}
int main(int argc,char **argv){
    assert(argc==2);
    StoryTags t={WP_CRYPT,2,80,1};
    StoryTimeline s{};
    StoryCatalog c{};
    {
        StoryStore db;
        assert(db.open(argv[1]));
        StoryTrack music{};
        music.frames=CLIP_RATE*200;music.tags=t;memset(music.hash,'c',64);
        assert(db.add(music,"Dark 'arches'") && !db.add(music,"Dark 'arches'"));
        music.tags.place=WP_TEMPLE;assert(db.add(music,"Cathedral"));
        music.bed=1;assert(db.add(music,"Drips"));
        assert(story_put(&s,StoryCue{1000,t,1,3},200000)==0);
        assert(db.save("book-a",200000,s) && db.save("book-b",200000,s));
        assert(!db.save("book-a",1000,s));
        assert(db.discard("book-a",100000,WP_CRYPT));
        assert(db.discard("book-a",100000,WP_CRYPT));
    }
    StoryStore db;
    assert(db.open(argv[1]) && db.read("book-a",200000,c,s,decode));
    assert(s.count==1 && c.count==3 && c.tracks[0].uses==2 && s.cues[0].music==1);
    assert(db.read("book-c",200000,c,s,decode) && !s.count);
    int score=0;
    assert(story_match(&c,t,50000,0,75,&score)==1 && score==100);
    assert(story_match(&c,t,50000,1,75,&score)==2 && score==94);
    t.mood=0;t.style=4;
    assert(!story_match(&c,t,50000,0,75,&score));
    assert(db.save("book-a",200000,s));
    assert(db.read("book-b",200000,c,s,decode) && s.count==1 && c.tracks[0].uses==1);
    StoryProposal proposals[5]={};
    const unsigned ms[]={69999,70000,100000,130000,130001};
    for(int i=0;i<5;i++){proposals[i].ms=ms[i];proposals[i].place=i==2?WP_FOREST:WP_CRYPT;}
    unsigned char hidden[5];
    assert(db.discarded("book-a",proposals,hidden,5));
    assert(!hidden[0] && hidden[1] && !hidden[2] && hidden[3] && !hidden[4]);
    assert(db.discarded("book-b",proposals,hidden,5));
    for(auto b:hidden)assert(!b);
    assert(db.clear_discards("book-a") && db.discarded("book-a",proposals,hidden,5));
    for(auto b:hidden)assert(!b);
    puts("PASS Soundtrack Library persistence, cross-book reuse, tags, threshold and variety");
}
