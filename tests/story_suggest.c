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
// Score the actual window, not merely its final proposal. This catches
// "free" evidence that would otherwise hide behind the confidence threshold.
static int window_scores(const StorySegment *s,size_t count,StorySuggestScore *scores){
    StorySuggestHit hits[ST_SUGGEST_TERMS]={0};
    memset(scores,0,WP_COUNT*sizeof(*scores));
    for(int p=0;p<WP_COUNT;p++)scores[p].first=UINT_MAX;
    int lang=st_suggest_language(s,0,count);
    for(size_t i=0;i<count;i++)st_suggest_scan(hits,s+i,lang);
    st_suggest_tally(hits,scores);
    return lang;
}
static void expect_place(const char *text,int place){
    StorySegment s[]={SEG(0,text),SEG(20,text),SEG(40,text),SEG(60,text)};
    StoryProposal p[4];
    assert(story_suggest(s,LEN(s),90000,NULL,0,NULL,p,LEN(p))==1);
    assert(p[0].place==place && p[0].confidence>=60);
}
static void expect_none(const char *text){
    StorySegment s[]={SEG(0,text),SEG(20,text),SEG(40,text),SEG(60,text)};
    StoryProposal p[4];
    assert(!story_suggest(s,LEN(s),90000,NULL,0,NULL,p,LEN(p)));
}
static int lexicon_has(int place,const char *form,int lang,int strength){
    for(int i=0;i<ST_SUGGEST_TERMS;i++)
        if(st_suggest_words[i].place==place &&
           st_suggest_strength(st_suggest_words+i,form,lang)==strength)return 1;
    return 0;
}
static void check_language_and_support(void){
    StorySuggestScore scores[WP_COUNT];
    const StorySegment by[]={SEG(0,"He walked by the river, by the old mill, by the fire."),
        SEG(20,"He walked by the river, by the old mill, by the fire.")};
    assert(window_scores(by,LEN(by),scores)==SS_EN && !scores[WP_VILLAGE].score);
    const StorySegment alter[]={SEG(0,"They altered the plan."),SEG(20,"They alter the plan and go by the gate.")};
    assert(window_scores(alter,LEN(alter),scores)==SS_EN && !scores[WP_TEMPLE].score);
    const StorySegment current[]={SEG(0,"the current king"),SEG(20,"the current king")};
    assert(window_scores(current,LEN(current),scores)==SS_EN && !scores[WP_RIVER].score);
    const StorySegment uncertain[]={SEG(0,"by alter blade marked"),SEG(20,"by alter blade marked")};
    assert(window_scores(uncertain,LEN(uncertain),scores)==SS_UNKNOWN);
    assert(!scores[WP_VILLAGE].score && !scores[WP_TEMPLE].score && !scores[WP_FOREST].score);
    const StorySegment danish_city[]={SEG(0,"Han gik gennem byen og så et marked og en gade."),
        SEG(20,"Han gik gennem byen og så et marked og en gade.")};
    assert(window_scores(danish_city,LEN(danish_city),scores)==SS_DA);
    assert(scores[WP_VILLAGE].anchors==3 && scores[WP_VILLAGE].score>=12);
    expect_place("Han gik gennem byen og så et marked og en gade.",WP_VILLAGE);
    expect_place("Han gik til en by med et marked og en gade.",WP_VILLAGE);
    expect_place("Han stod ved et alter med røgelse og det store tempel.",WP_TEMPLE);

    // Every explicitly ambiguous EN form is support-only (spell is promoted
    // by Magic context, never by spelling a word out).
    const struct {int place;const char *word;} weak[]={
        {WP_MAGIC,"spell"},{WP_TAVERN,"mug"},{WP_VILLAGE,"stall"},
        {WP_PASS,"hail"},{WP_VILLAGE,"crowd"},
        {WP_VILLAGE,"square"},{WP_RIVER,"current"},{WP_RIVER,"stream"},
        {WP_STORE,"cart"},{WP_OCEAN,"sail"}
    };
    for(size_t i=0;i<LEN(weak);i++)assert(lexicon_has(weak[i].place,weak[i].word,SS_EN,SS_WEAK));
    expect_none("They spell out the words, mug a man, stall for time, hail a cab, crowd the fair and square cart, sail on, watch the current stream.");
    expect_none("He saw the market and street."); // two anchors still not three concepts
    expect_place("The market and the street held a crowd in the square.",WP_VILLAGE);
    const StorySegment only_weak_late[]={SEG(0,"the market and street"),SEG(20,"the crowd and square"),SEG(40,"the crowd and square")};
    StoryProposal p[4];
    assert(!story_suggest(only_weak_late,LEN(only_weak_late),90000,NULL,0,NULL,p,LEN(p)));
}
static void check_danish_forms(void){
    expect_place("træet, fuglen, bladet, stien",WP_FOREST);
    expect_place("markedspladsen, gaderne, torvet",WP_VILLAGE);
    expect_place("The marketplace, street and village.",WP_VILLAGE);
    const struct {int place;const char *word;} forms[]={
        {WP_FOREST,"skovene"},{WP_FOREST,"stierne"},{WP_FOREST,"skovsti"},{WP_FOREST,"skovbund"},
        {WP_OCEAN,"bølgerne"},{WP_OCEAN,"kysterne"},{WP_OCEAN,"havbund"},
        {WP_PASS,"bjergene"},{WP_PASS,"klipperne"},{WP_PASS,"stormene"},
        {WP_PASS,"bjergsti"},{WP_PASS,"bjergpas"},{WP_PASS,"snedriver"},
        {WP_VILLAGE,"landsbyerne"},{WP_VILLAGE,"byerne"},{WP_VILLAGE,"markederne"},{WP_VILLAGE,"markedsplads"},
        {WP_CRYPT,"kisten"},{WP_CRYPT,"gravkamret"},{WP_TEMPLE,"templerne"},
        {WP_TAVERN,"kroerne"},{WP_RIVER,"flodbred"}
    };
    for(size_t i=0;i<LEN(forms);i++)assert(lexicon_has(forms[i].place,forms[i].word,SS_DA,SS_ANCHOR));
    assert(lexicon_has(WP_CRYPT,"kirkegård",SS_DA,SS_WEAK));
    expect_none("kirkegård, kirkegården, kirkegårde");
}
static void check_litrpg(void){
    expect_place("The dungeon corridor, torches, the boss chamber ahead.",WP_CRYPT);
    expect_place("On floor 14 of the dungeon they crossed the labyrinth into a cavern.",WP_CRYPT);
    expect_place("Level three of the dungeon was dark, torches flickered, the boss chamber lay ahead in the labyrinth.",WP_CRYPT);
    expect_place("Level up, he thought, walking into the guild hall where the tavern keeper poured ale into a tankard.",WP_TAVERN);
    expect_place("Level Up! The dungeon corridor, torches, the boss chamber ahead in the labyrinth.",WP_CRYPT);
    expect_place("Strength 14 was enough and agility 12 had helped; the dungeon corridor led to the boss chamber through the labyrinth.",WP_CRYPT);
    expect_place("Character sheet in hand, he entered the guild hall where the innkeeper offered ale.",WP_TAVERN);


    expect_place("The guild hall had a hearth and the innkeeper served ale.",WP_TAVERN);
    expect_place("The guildhall had a hearth and the innkeeper served ale.",WP_TAVERN);
    expect_place("The starting town, town square, the marketplace and the safe zone.",WP_VILLAGE);
    expect_place("The starting village, town square, and the market.",WP_VILLAGE);
    expect_place("He drew mana and traced runes to cast the spell.",WP_MAGIC);
    StorySuggestScore scores[WP_COUNT];
    const StorySegment magic[]={SEG(0,"The spell, mana, runes."),SEG(20,"The spell, mana, runes.")};
    window_scores(magic,LEN(magic),scores);
    assert(scores[WP_MAGIC].anchors==3 && scores[WP_MAGIC].score==15);
    const StorySegment phrase[]={SEG(0,"the town square"),SEG(20,"the town square")};
    window_scores(phrase,LEN(phrase),scores);
    assert(scores[WP_VILLAGE].anchors==1 && scores[WP_VILLAGE].distinct==1);
    const StorySegment broken[]={SEG(0,"the boss. Chamber"),SEG(20,"the boss. Chamber")};
    window_scores(broken,LEN(broken),scores);
    assert(!scores[WP_CRYPT].score);

    const StorySegment stats[]={
        SEG(0,"Strength 14, Agility 12, Mana 50, Runes 3, Spell slots 2"),
        SEG(20,"Strength fourteen, Agility twelve, Mana fifty, Runes three, Spell slots two"),
        SEG(40,"Mana 50/100\nRunes 3\nSpell slots 2"),
        SEG(60,"[Level Up! New skill: dungeon boss chamber torches]")
    };
    window_scores(stats,LEN(stats),scores);
    for(int i=0;i<WP_COUNT;i++)assert(!scores[i].score);
    StoryProposal p[4];
    assert(!story_suggest(stats,LEN(stats),90000,NULL,0,NULL,p,LEN(p)));
    // Explicit messages remain silent, even with usable scene vocabulary.
    const StorySegment short_ui[]={
        SEG(0,"Strength 14, Agility 12, Mana 50"),
        SEG(20,"Mana 50/100"),
        SEG(40,"Quest complete: dungeon boss chamber torches"),
        SEG(60,"Character sheet mana runes spell")
    };
    window_scores(short_ui,LEN(short_ui),scores);
    for(int i=0;i<WP_COUNT;i++)assert(!scores[i].score);
    // Keep a following narrative sentence but discard bracketed payload.
    const StorySegment mixed_ui[]={
        SEG(0,"[Level Up! New skill: dungeon boss chamber torches] The guild hall had a hearth and the innkeeper served ale."),
        SEG(20,"[Quest complete: dungeon boss chamber torches] The guild hall had a hearth and the innkeeper served ale."),
        SEG(40,"[System notification: New skill: mana runes spell] The guild hall had a hearth and the innkeeper served ale.")
    };
    assert(window_scores(mixed_ui,LEN(mixed_ui),scores)==SS_EN);
    assert(!scores[WP_CRYPT].score && !scores[WP_MAGIC].score && scores[WP_TAVERN].score>=12);
    assert(story_suggest(mixed_ui,LEN(mixed_ui),90000,NULL,0,NULL,p,LEN(p))==1 && p[0].place==WP_TAVERN);
    const StorySegment mixed_stats[]={
        SEG(0,"Mana 50, Runes 3, Spell slots 2. The guild hall had a hearth and the innkeeper served ale."),
        SEG(20,"Mana 50/100. The guild hall had a hearth and the innkeeper served ale."),
        SEG(40,"Strength fourteen; Runes 3; Spell slots 2. The guild hall had a hearth and the innkeeper served ale.")
    };
    assert(window_scores(mixed_stats,LEN(mixed_stats),scores)==SS_EN);
    assert(!scores[WP_MAGIC].score && scores[WP_TAVERN].score>=12);
    assert(story_suggest(mixed_stats,LEN(mixed_stats),90000,NULL,0,NULL,p,LEN(p))==1 && p[0].place==WP_TAVERN);

    expect_none("Level Up!");
    expect_none("[System notification: Level Up! dungeon boss chamber torches]");
    expect_none("Character sheet: mana runes spell");
    expect_place("Mana fire crackled across the runes and the spell came alive.",WP_MAGIC);
    expect_none("Quest complete: dungeon boss chamber torches");
    expect_none("Quest accepted: dungeon boss chamber torches");
    expect_none("Achievement unlocked: dungeon boss chamber torches");
    expect_none("New skill: dungeon boss chamber torches");
    expect_none("Skill acquired: dungeon boss chamber torches");
    expect_none("You have reached level 14: dungeon boss chamber torches");
    expect_place(TAVERN "\n[Level Up! New skill: dungeon boss chamber torches]\nMana 25",WP_TAVERN);

    // Inspect the output phrase, not just its place. Exactly known forms.
    const StorySegment dungeon[]={SEG(0,"The dungeon corridor, torches, the boss chamber ahead."),
        SEG(20,"The dungeon corridor, torches, the boss chamber ahead."),SEG(40,"The dungeon corridor, torches, the boss chamber ahead.")};
    assert(story_suggest(dungeon,LEN(dungeon),90000,NULL,0,NULL,p,LEN(p))==1);
    assert(!strcmp(p[0].evidence[0],"boss chamber") && !strcmp(p[0].evidence[1],"dungeon corridor"));
}
int main(void){
    StoryProposal p[8];
    check_language_and_support();
    check_danish_forms();
    check_litrpg();
    check_journey(journey,LEN(journey));
    check_journey(danish,LEN(danish));
    assert(story_suggest(danish,LEN(danish),450000,NULL,0,NULL,p,LEN(p))==3);
    assert(!strcmp(p[1].evidence[1],"træer"));

    // One line, even with many keywords, is not a scene. A long caption is
    // counted once by its start, and a single word repeated is not diversity.
    const StorySegment single[]={{20000,210000,FOREST}};
    const StorySegment repeated[]={SEG(0,"forest forest forest"),SEG(20,"forest woods skoven"),SEG(40,"forest")};
    const StorySegment low[]={SEG(0,"the market"),SEG(20,"the street"),SEG(40,"a road")};
    const StorySegment substrings[]={SEG(0,"marketblob streetblob squareblob crowdblob"),
        SEG(20,"marketblob streetblob squareblob crowdblob"),SEG(40,"marketblob streetblob squareblob crowdblob")};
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

    puts("PASS Story suggestions: EN/DA false friends and forms, LitRPG scenes and system-message abstention, timeline, weather fallback, hysteresis, hand cues and bounds");
}
