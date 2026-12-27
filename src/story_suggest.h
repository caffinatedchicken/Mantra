// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "world.h"
#include <stddef.h>
#include <limits.h>

// The sensor has no I/O, persistence, audio work or knowledge of a book's
// identity. The caller owns the sorted UTF-8 segments and the proposal buffer.
enum { ST_SUGGEST_WORD=32, ST_SUGGEST_EVIDENCE=3, ST_SUGGEST_CUE_RADIUS=30000 };
typedef struct { unsigned start_ms,end_ms; const char *text; } StorySegment;
typedef struct {
    unsigned ms;
    int place,confidence;
    char evidence[ST_SUGGEST_EVIDENCE][ST_SUGGEST_WORD];
} StoryProposal;
typedef struct {
    unsigned window_ms,step_ms,min_scene_ms;
    int min_confidence,score_margin;
} StorySuggestOptions;

static inline StorySuggestOptions story_suggest_defaults(void){
    StorySuggestOptions o={60000,15000,120000,60,3};
    return o;
}

// Each row is one concept, not one spelling: inflections/translations cannot
// inflate distinct evidence. Pipe-separated complete lowercase words, UTF-8.
// Generic terms have less weight. Weather alone is a fallback for Mountain.
typedef struct { int place,weight,weather; const char *forms; } StorySuggestWord;
static const StorySuggestWord st_suggest_words[]={
    {WP_VILLAGE,4,0,"market|markets|marked|markedet|markeder"},
    {WP_VILLAGE,4,0,"street|streets|gade|gaden|gader"},
    {WP_VILLAGE,4,0,"square|squares|torv|torvet|torve"},
    {WP_VILLAGE,3,0,"crowd|crowds|menneskemængde|menneskemængden|folkemængde"},
    {WP_VILLAGE,4,0,"village|villages|landsby|landsbyen|landsbyer"},
    {WP_VILLAGE,3,0,"city|town|cities|towns|by|byen|byer"},
    {WP_VILLAGE,3,0,"vendor|vendors|stall|stalls|bod|boder|handlende"},
    {WP_VILLAGE,3,0,"cobblestones|brosten"},
    {WP_FOREST,4,0,"forest|forests|woods|woodland|skov|skoven|skove"},
    {WP_FOREST,4,0,"tree|trees|træ|træer|træerne"},
    {WP_FOREST,3,0,"path|paths|sti|stien|stier"},
    {WP_FOREST,4,0,"leaf|leaves|blad|bladene|blade|løv"},
    {WP_FOREST,3,0,"bird|birds|fugl|fugle|fuglene"},
    {WP_FOREST,4,0,"undergrowth|brushwood|underskov|krat"},
    {WP_FOREST,4,0,"canopy|treetops|trætoppe|trækroner"},
    {WP_PASS,3,1,"storm|storms|stormen|storme"},
    {WP_PASS,4,1,"snow|snowfall|sne|sneen|snefald"},
    {WP_PASS,4,1,"blizzard|blizzards|snestorm|snestormen"},
    {WP_PASS,3,1,"hail|sleet|hagl|slud"},
    {WP_PASS,3,1,"freezing|frost|frostvejr"},
    {WP_PASS,4,0,"mountain|mountains|bjerg|bjerge|bjerget"},
    {WP_PASS,4,0,"summit|peak|peaks|bjergtop|bjergtoppe"},
    {WP_PASS,4,0,"cliff|cliffs|precipice|klippe|klipper"},
    {WP_PASS,4,0,"ridge|ridges|bjergkam|bjergkammen"},
    {WP_PASS,4,0,"glacier|glaciers|gletsjer|gletsjeren"},
    {WP_TAVERN,4,0,"tavern|taverns|inn|inns|kro|kroen|kroer"},
    {WP_TAVERN,4,0,"ale|beer|øl|øllen"},
    {WP_TAVERN,4,0,"tankard|tankards|mug|mugs|ølkrus|krus"},
    {WP_TAVERN,4,0,"bartender|innkeeper|barmaid|krovært|kroværten"},
    {WP_TAVERN,3,0,"hearth|fireplace|ildsted|pejs|pejsen"},
    {WP_TAVERN,3,0,"patrons|drunkards|stamgæster|drukkenbolte"},
    {WP_OCEAN,4,0,"ocean|sea|hav|havet"},
    {WP_OCEAN,4,0,"waves|surf|bølger|brænding"},
    {WP_OCEAN,4,0,"shoreline|coast|kyst|kysten|kyster"},
    {WP_OCEAN,3,0,"seagull|seagulls|måge|måger"},
    {WP_OCEAN,4,0,"sail|sails|sejl|sejlene"},
    {WP_RIVER,4,0,"river|rivers|flod|floden|floder"},
    {WP_RIVER,4,0,"brook|stream|brooklet|bæk|bækken|vandløb"},
    {WP_RIVER,4,0,"riverbank|riverbanks|flodbred|flodbredden"},
    {WP_RIVER,4,0,"rapids|waterfall|waterfalls|strømhvirvler|vandfald"},
    {WP_RIVER,3,0,"current|currents|strømmen|vandstrøm"},
    {WP_CRYPT,4,0,"crypt|crypts|krypt|krypten"},
    {WP_CRYPT,4,0,"tomb|tombs|gravkammer|gravkamre"},
    {WP_CRYPT,4,0,"sarcophagus|sarcophagi|sarkofag|sarkofager"},
    {WP_CRYPT,4,0,"coffin|coffins|kiste|ligkiste|ligkister"},
    {WP_CRYPT,3,0,"catacombs|katakomber|katakomberne"},
    {WP_HORROR,4,0,"haunting|haunted|hjemsøgt|hjemsøgelse"},
    {WP_HORROR,4,0,"apparition|apparitions|gespenst|genfærd"},
    {WP_HORROR,3,0,"screams|screaming|rædselsskrig|skrig"},
    {WP_HORROR,3,0,"nightmare|nightmares|mareridt|mareridtet"},
    {WP_HORROR,3,0,"whispers|whispering|hvisken|hviskede"},
    {WP_WALK,3,0,"walking|walked|vandrede|vandring"},
    {WP_WALK,4,0,"footsteps|footfall|fodtrin"},
    {WP_WALK,4,0,"trail|trails|vandresti|vandrestier"},
    {WP_WALK,3,0,"gravel|grus|gruset"},
    {WP_WALK,3,0,"pavement|sidewalk|fortov|fortovet"},
    {WP_STORE,4,0,"supermarket|supermarkets|supermarked|supermarkedet"},
    {WP_STORE,4,0,"checkout|checkouts|kassebånd|kasseapparat"},
    {WP_STORE,4,0,"trolley|cart|carts|indkøbsvogn|indkøbsvogne"},
    {WP_STORE,4,0,"aisles|aisle|varegang|varegange"},
    {WP_STORE,3,0,"groceries|dagligvarer|købmandsvarer"},
    {WP_SHIP,4,0,"starship|spaceship|rumskib|rumskibet"},
    {WP_SHIP,4,0,"airlock|airlocks|luftsluse|luftslusen"},
    {WP_SHIP,4,0,"reactor|reactors|reaktor|reaktoren"},
    {WP_SHIP,4,0,"thrusters|thruster|manøvremotor|manøvremotorer"},
    {WP_SHIP,4,0,"cockpit|cockpits|førerkabine"},
    {WP_TEMPLE,4,0,"temple|temples|tempel|templet|templer"},
    {WP_TEMPLE,4,0,"altar|altars|alter|alteret"},
    {WP_TEMPLE,4,0,"incense|røgelse|røgelsen"},
    {WP_TEMPLE,3,0,"priests|priest|præst|præster"},
    {WP_TEMPLE,3,0,"chanting|chants|messede|messende"},
    {WP_MAGIC,4,0,"spell|spells|trylleformular|trylleformularer"},
    {WP_MAGIC,4,0,"enchanted|enchantment|fortryllet|fortryllelse"},
    {WP_MAGIC,4,0,"runes|rune|runer|runerne"},
    {WP_MAGIC,3,0,"crystal|crystals|krystal|krystaller"},
    {WP_MAGIC,4,0,"sorcery|witchcraft|trolddom|heksekunst"}
};
enum { ST_SUGGEST_TERMS=sizeof(st_suggest_words)/sizeof(st_suggest_words[0]) };
typedef struct {
    unsigned first,last;
    char word[ST_SUGGEST_WORD]; // Only a matched lexicon word, never arbitrary text.
} StorySuggestHit;

// Locale-independent decoding; malformed UTF-8 and other alphabets cannot
// accidentally produce a partial English or Danish word.
static inline unsigned st_suggest_cp(const unsigned char **p){
    unsigned c=*(*p)++;
    if(c<128)return c;
    int n=c>=0xc2 && c<=0xdf?1:c>=0xe0 && c<=0xef?2:c>=0xf0 && c<=0xf4?3:0;
    if(!n)return 0xfffd;
    c&=(1u<<(6-n))-1;
    for(int i=0;i<n;i++){
        unsigned next=**p;
        if((next&0xc0)!=0x80)return 0xfffd;
        ++*p;c=(c<<6)|(next&63);
    }
    if(c<(n==1?0x80u:n==2?0x800u:0x10000u) || c>0x10ffffu ||
       (c>=0xd800 && c<=0xdfff))return 0xfffd;
    return c;
}
static inline int st_suggest_wordchar(unsigned c){
    if(c<128)return (c>='a' && c<='z') || (c>='A' && c<='Z') ||
        (c>='0' && c<='9') || c=='_';
    // Unicode whitespace, guillemets, typographic punctuation, BOM.
    return !(c==0xa0 || c==0xab || c==0xbb || c==0x1680 ||
             (c>=0x2000 && c<=0x206f) || c==0x3000 || c==0xfeff);
}
static inline int st_suggest_token(const unsigned char **p,char *word){
    int len=0,valid=1;
    while(**p){
        const unsigned char *next=*p;
        unsigned c=st_suggest_cp(&next);
        *p=next;
        if(!st_suggest_wordchar(c)){
            if(len || !valid)break;
            continue;
        }
        if(c>='A' && c<='Z')c+=32;
        if(c==0xc6 || c==0xd8 || c==0xc5)c+=32; // Æ Ø Å
        if(c<128 && len<ST_SUGGEST_WORD-1)word[len++]=(char)c;
        else if((c==0xe6 || c==0xf8 || c==0xe5) && len<ST_SUGGEST_WORD-2){
            word[len++]=(char)0xc3;word[len++]=(char)(0x80|(c&63));
        }else valid=0;
    }
    word[len]=0;
    return valid && len;
}
static inline int st_suggest_matches(const char *forms,const char *word){
    size_t n=strlen(word);
    do{
        const char *end=strchr(forms,'|');
        size_t m=end?(size_t)(end-forms):strlen(forms);
        if(n==m && !memcmp(forms,word,n))return 1;
        if(!end)break;
        forms=end+1;
    }while(*forms);
    return 0;
}
static inline void st_suggest_scan(StorySuggestHit *hits,const StorySegment *s){
    const unsigned char *p=(const unsigned char *)s->text;
    char word[ST_SUGGEST_WORD];
    while(*p){
        if(!st_suggest_token(&p,word))continue;
        for(int i=0;i<ST_SUGGEST_TERMS;i++){
            if(!st_suggest_matches(st_suggest_words[i].forms,word))continue;
            StorySuggestHit *h=hits+i;
            if(!h->word[0]){
                h->first=s->start_ms;
                strcpy(h->word,word);
            }
            h->last=s->start_ms;
        }
    }
}

typedef struct { int score,distinct,anchor; unsigned first,last; } StorySuggestScore;
static inline int st_suggest_confidence(int score){return score>=20?100:score*5;}
static inline int st_suggest_eligible(const StorySuggestScore *s,const StorySuggestOptions *o){
    return s->distinct>=3 && s->last-s->first>=o->step_ms &&
        st_suggest_confidence(s->score)>=o->min_confidence;
}
static inline int st_suggest_window(const StorySegment *segments,size_t first,size_t end,
                                    const StorySuggestOptions *o,StoryProposal *out){
    StorySuggestHit hits[ST_SUGGEST_TERMS]={0};
    StorySuggestScore scores[WP_COUNT]={0};
    for(size_t i=first;i<end;i++)st_suggest_scan(hits,segments+i);
    for(int i=0;i<ST_SUGGEST_TERMS;i++){
        const StorySuggestHit *h=hits+i;
        const StorySuggestWord *w=st_suggest_words+i;
        if(!h->word[0])continue;
        StorySuggestScore *s=scores+w->place;
        // Repeat bonus is capped at one; a word repeated 100 times in a
        // single line contributes no more than a word said once.
        s->score+=w->weight+(h->last>h->first);
        if(!s->distinct || h->first<s->first)s->first=h->first;
        if(h->last>s->last)s->last=h->last;
        s->distinct++;
        if(!w->weather)s->anchor=1;
    }
    // Weather-only Mountain yields to a supported location, not to an
    // isolated mention of another place. Ambiguous locations still abstain.
    if(!scores[WP_PASS].anchor)
        for(int p=0;p<WP_SILENCE;p++)
            if(p!=WP_PASS && st_suggest_eligible(scores+p,o)){
                scores[WP_PASS].score=0;break;
            }
    int best=-1,second=0;
    for(int p=0;p<WP_SILENCE;p++){
        if(best<0 || scores[p].score>scores[best].score){
            if(best>=0)second=scores[best].score;
            best=p;
        }else if(scores[p].score>second)second=scores[p].score;
    }
    if(best<0 || !st_suggest_eligible(scores+best,o) ||
       scores[best].score-second<o->score_margin)return 0;

    memset(out,0,sizeof(*out));
    out->ms=scores[best].first;
    out->place=best;
    out->confidence=st_suggest_confidence(scores[best].score);
    // Pick up to three distinct concepts, strongest first; table order
    // breaks ties. Copy only matched, normalized lexicon words.
    unsigned char used[ST_SUGGEST_TERMS]={0};
    for(int j=0;j<ST_SUGGEST_EVIDENCE;j++){
        int pick=-1,rank=0;
        for(int i=0;i<ST_SUGGEST_TERMS;i++){
            if(used[i] || !hits[i].word[0] || st_suggest_words[i].place!=best)continue;
            int r=st_suggest_words[i].weight*2+(hits[i].last>hits[i].first);
            if(r>rank){rank=r;pick=i;}
        }
        if(pick<0)break;
        used[pick]=1;strcpy(out->evidence[j],hits[pick].word);
    }
    return 1;
}

// Returns proposal count (bounded by capacity), or -1 for invalid arguments,
// times or options. Segments must be sorted by start_ms, use nonempty time
// ranges, and start inside duration. Assign a segment to windows by its START,
// not its full duration, so long captions cannot fabricate repeated evidence.
// existing_ms is a read-only snapshot of all existing cue starts. A confirmed
// nearby scene is consumed even if suppressed, so it cannot reappear later.
static inline int story_suggest(const StorySegment *segments,size_t count,unsigned duration,
                                const unsigned *existing_ms,size_t existing_count,
                                const StorySuggestOptions *options,StoryProposal *out,size_t capacity){
    StorySuggestOptions defaults=story_suggest_defaults();
    const StorySuggestOptions *o=options?options:&defaults;
    if((count && !segments) || (existing_count && !existing_ms) ||
       (capacity && !out) || capacity>INT_MAX || o->step_ms<1000 ||
       o->step_ms>o->window_ms/2 || o->min_scene_ms<o->step_ms ||
       o->min_confidence<1 || o->min_confidence>100 || o->score_margin<1)return -1;
    for(size_t i=0;i<count;i++)
        if(!segments[i].text || segments[i].start_ms>=duration ||
           segments[i].end_ms<=segments[i].start_ms ||
           (i && segments[i].start_ms<segments[i-1].start_ms))return -1;
    if(!count || !capacity)return 0;

    StoryProposal pending;
    int active=-1,have_pending=0,n=0;
    unsigned last_switch=0;
    size_t first=0,end=0;
    for(uint64_t w=0;w<duration;w+=o->step_ms){
        while(first<count && segments[first].start_ms<w)first++;
        if(first==count)break;
        if(end<first)end=first;
        while(end<count && segments[end].start_ms<w+o->window_ms)end++;
        StoryProposal candidate;
        if(!st_suggest_window(segments,first,end,o,&candidate) || candidate.place==active){
            have_pending=0;continue;
        }
        if(!have_pending || candidate.place!=pending.place){
            pending=candidate;have_pending=1;continue;
        }
        // Two adjacent windows agree. Use the first window's earliest
        // evidence time, not the beginning of a look-ahead window.
        if(active>=0 && (pending.ms<last_switch || pending.ms-last_switch<o->min_scene_ms)){
            pending=candidate;continue;
        }
        if(candidate.confidence<pending.confidence)pending.confidence=candidate.confidence;
        active=pending.place;last_switch=pending.ms;have_pending=0;
        int near=0;
        for(size_t i=0;i<existing_count;i++){
            unsigned t=existing_ms[i],m=pending.ms;
            if((t>m?t-m:m-t)<=ST_SUGGEST_CUE_RADIUS){near=1;break;}
        }
        if(!near){
            out[n++]=pending;
            if((size_t)n==capacity)break;
        }
    }
    return n;
}
