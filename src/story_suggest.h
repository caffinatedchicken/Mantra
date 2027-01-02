// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "world.h"
#include <stddef.h>
#include <limits.h>
#include <string.h>
#include <stdint.h>

// The sensor has no I/O, persistence, audio work or knowledge of a book's
// identity. The caller owns the sorted UTF-8 segments and the proposal buffer.
enum { ST_SUGGEST_WORD=32, ST_SUGGEST_EVIDENCE=3, ST_SUGGEST_CUE_RADIUS=30000 };
typedef int (*StoryCancel)(void *);
typedef struct { unsigned start_ms,end_ms; const char *text; } StorySegment;
enum { ST_BRAIN_OFF, ST_BRAIN_PRESENT, ST_BRAIN_MENTIONED, ST_BRAIN_UNSURE };
typedef struct {
    unsigned ms;
    int place,confidence;
    char evidence[ST_SUGGEST_EVIDENCE][ST_SUGGEST_WORD];
    int brain; // Post-classifier annotation only; M1 always initializes to OFF.
} StoryProposal;
static inline int story_brain_visible(const StoryProposal *p,int show_hidden){
    return p->brain!=ST_BRAIN_MENTIONED||show_hidden;
}
typedef struct {
    unsigned window_ms,step_ms,min_scene_ms;
    int min_confidence,score_margin;
} StorySuggestOptions;

static inline StorySuggestOptions story_suggest_defaults(void){
    StorySuggestOptions o={60000,15000,120000,60,3};
    return o;
}

// One row per concept: inflections/translations cannot inflate distinct
// evidence. All forms are UTF-8 lowercase words or two-word phrases.
// EN/DA anchors are separate; weak forms only support established anchors.
// da_only forms collide with English words and require a clear Danish window.
// The spell flag restores a weak English spell to anchor weight only in a
// window with two independent Magic anchors (e.g. mana and runes).
enum { SS_UNKNOWN,SS_EN,SS_DA };
enum { SS_WEAK=1,SS_ANCHOR=2 };
typedef struct {
    int place,weight,weather,spell;
    const char *en,*da,*en_weak,*da_weak,*da_only;
} StorySuggestWord;
#define SS_WORD(p,w,en,da) {p,w,0,0,en,da,NULL,NULL,NULL}
#define SS_WEATHER(w,en,da) {WP_PASS,w,1,0,en,da,NULL,NULL,NULL}
static const StorySuggestWord st_suggest_words[]={
    {WP_VILLAGE,4,0,0,"market|markets|marketplace|marketplaces","markedet|markeder|markederne|markedsplads|markedspladsen|markedspladser|markedspladserne",NULL,NULL,"marked"},
    SS_WORD(WP_VILLAGE,4,"street|streets","gade|gaden|gader|gaderne"),
    {WP_VILLAGE,4,0,0,"town square|town squares","torv|torvet|torve|torvene","square|squares",NULL,NULL},
    {WP_VILLAGE,3,0,0,NULL,"menneskemængde|menneskemængden|menneskemængder|menneskemængderne|folkemængde|folkemængden|folkemængder|folkemængderne","crowd|crowds",NULL,NULL},
    SS_WORD(WP_VILLAGE,4,"village|villages|starting village","landsby|landsbyen|landsbyer|landsbyerne"),
    {WP_VILLAGE,3,0,0,"city|town|cities|towns|starting town","byen|byer|byerne",NULL,NULL,"by"},
    {WP_VILLAGE,3,0,0,"vendor|vendors","bod|boden|boder|boderne|handlende","stall|stalls",NULL,NULL},
    SS_WORD(WP_VILLAGE,3,"cobblestones","brosten|brostenen|brostenene"),
    {WP_VILLAGE,3,0,0,NULL,NULL,"safe zone|safe zones","sikker zone",NULL},
    SS_WORD(WP_FOREST,4,"forest|forests|woods|woodland","skov|skoven|skove|skovene"),
    SS_WORD(WP_FOREST,4,"tree|trees","træ|træet|træer|træerne"),
    SS_WORD(WP_FOREST,3,"path|paths","sti|stien|stier|stierne|skovsti|skovstien|skovstier|skovstierne"),
    {WP_FOREST,4,0,0,"leaf|leaves","blad|bladet|bladene|løv|løvet",NULL,NULL,"blade"},
    SS_WORD(WP_FOREST,3,"bird|birds","fugl|fuglen|fugle|fuglene"),
    SS_WORD(WP_FOREST,4,"undergrowth|brushwood","underskov|underskoven|krat|krattet|skovbund|skovbunden"),
    SS_WORD(WP_FOREST,4,"canopy|treetops","trætop|trætoppen|trætoppe|trætoppene|trækroner|trækronerne"),
    SS_WEATHER(3,"storm|storms","storm|stormen|storme|stormene"),
    SS_WEATHER(4,"snow|snowfall","sne|sneen|snefald|snefaldet"),
    SS_WEATHER(4,"blizzard|blizzards","snestorm|snestormen|snestorme|snestormene"),
    {WP_PASS,3,1,0,"sleet","slud","hail", "hagl",NULL},
    SS_WEATHER(3,"freezing|frost","frost|frostvejr"),
    SS_WEATHER(4,"snowdrift|snowdrifts","snedrive|snedriven|snedriver|snedriverne"),
    SS_WORD(WP_PASS,4,"mountain|mountains","bjerg|bjerget|bjerge|bjergene"),
    SS_WORD(WP_PASS,4,"summit|peak|peaks","bjergtop|bjergtoppen|bjergtoppe|bjergtoppene"),
    SS_WORD(WP_PASS,4,"cliff|cliffs|precipice","klippe|klippen|klipper|klipperne"),
    SS_WORD(WP_PASS,4,"ridge|ridges","bjergkam|bjergkammen|bjergkamme|bjergkammene"),
    SS_WORD(WP_PASS,4,"glacier|glaciers","gletsjer|gletsjeren|gletsjere|gletsjerne"),
    SS_WORD(WP_PASS,4,"mountain pass|mountain trail","bjergsti|bjergstien|bjergstier|bjergstierne|bjergpas|bjergpasset|bjergpassene"),
    SS_WORD(WP_TAVERN,4,"tavern|taverns|inn|inns","kro|kroen|kroer|kroerne"),
    SS_WORD(WP_TAVERN,4,"ale|beer","øl|øllen"),
    {WP_TAVERN,4,0,0,"tankard|tankards","ølkrus|ølkruset|krus|kruset|krusene","mug|mugs",NULL,NULL},
    SS_WORD(WP_TAVERN,4,"bartender|innkeeper|barmaid","krovært|kroværten|kroværter|kroværterne"),
    SS_WORD(WP_TAVERN,3,"hearth|fireplace","ildsted|ildstedet|pejs|pejsen|pejse|pejsene"),
    SS_WORD(WP_TAVERN,3,"patrons|drunkards","stamgæst|stamgæsten|stamgæster|stamgæsterne|drukkenbolte"),
    SS_WORD(WP_TAVERN,4,"guild hall|guild halls|guildhall|guildhalls","laugshal|laugshallen"),
    SS_WORD(WP_OCEAN,4,"ocean|sea","hav|havet|havene"),
    SS_WORD(WP_OCEAN,4,"waves|surf","bølge|bølgen|bølger|bølgerne|brænding|brændingen"),
    SS_WORD(WP_OCEAN,4,"shoreline|coast","kyst|kysten|kyster|kysterne"),
    SS_WORD(WP_OCEAN,3,"seagull|seagulls","måge|mågen|måger|mågerne"),
    {WP_OCEAN,4,0,0,NULL,"sejl|sejlet|sejlene","sail|sails",NULL,NULL},
    SS_WORD(WP_OCEAN,4,"seabed|seafloor","havbund|havbunden"),
    SS_WORD(WP_RIVER,4,"river|rivers","flod|floden|floder|floderne"),
    {WP_RIVER,4,0,0,"brook|brooks|brooklet","bæk|bækken|bække|bækkene|vandløb|vandløbet|vandløbene","stream|streams",NULL,NULL},
    SS_WORD(WP_RIVER,4,"riverbank|riverbanks","flodbred|flodbredden|flodbredder|flodbredderne"),
    SS_WORD(WP_RIVER,4,"rapids|waterfall|waterfalls","strømhvirvler|vandfald|vandfaldet|vandfaldene"),
    {WP_RIVER,3,0,0,NULL,"vandstrøm|vandstrømmen","current|currents","strømmen",NULL},
    SS_WORD(WP_CRYPT,4,"crypt|crypts","krypt|krypten|krypter|krypterne"),
    SS_WORD(WP_CRYPT,4,"tomb|tombs","gravkammer|gravkammeret|gravkamret|gravkamre|gravkamrene"),
    SS_WORD(WP_CRYPT,4,"sarcophagus|sarcophagi","sarkofag|sarkofagen|sarkofager|sarkofagerne"),
    SS_WORD(WP_CRYPT,4,"coffin|coffins","kiste|kisten|kister|kisterne|ligkiste|ligkisten|ligkister|ligkisterne"),
    SS_WORD(WP_CRYPT,3,"catacombs","katakomber|katakomberne"),
    // "Floor N of the dungeon" matches the dungeon anchor; floors alone do not.
    SS_WORD(WP_CRYPT,4,"dungeon|dungeons|dungeon corridor|dungeon corridors|dungeon floor|dungeon floors","fangekælder|fangekælderen|fangekældre|fangekældrene"),
    SS_WORD(WP_CRYPT,4,"labyrinth|labyrinths","labyrint|labyrinten|labyrinter|labyrinterne"),
    SS_WORD(WP_CRYPT,4,"cave|caves|cavern|caverns","hule|hulen|huler|hulerne|grotte|grotten|grotter|grotterne"),
    SS_WORD(WP_CRYPT,5,"boss room|boss rooms|boss chamber|boss chambers",NULL),
    {WP_CRYPT,3,0,0,NULL,NULL,"torch|torches","fakkel|faklen|fakler|faklerne",NULL},
    {WP_CRYPT,3,0,0,NULL,NULL,"graveyard|graveyards","kirkegård|kirkegården|kirkegårde|kirkegårdene",NULL},
    SS_WORD(WP_HORROR,4,"haunting|haunted","hjemsøgt|hjemsøgelse"),
    SS_WORD(WP_HORROR,4,"apparition|apparitions","gespenst|genfærd"),
    SS_WORD(WP_HORROR,3,"screams|screaming","rædselsskrig|skrig"),
    SS_WORD(WP_HORROR,3,"nightmare|nightmares","mareridt|mareridtet"),
    SS_WORD(WP_HORROR,3,"whispers|whispering","hvisken|hviskede"),
    SS_WORD(WP_WALK,3,"walking|walked","vandrede|vandring"),
    SS_WORD(WP_WALK,4,"footsteps|footfall","fodtrin"),
    SS_WORD(WP_WALK,4,"trail|trails","vandresti|vandrestien|vandrestier|vandrestierne"),
    SS_WORD(WP_WALK,3,"gravel","grus|gruset"),
    SS_WORD(WP_WALK,3,"pavement|sidewalk","fortov|fortovet|fortove|fortovene"),
    SS_WORD(WP_STORE,4,"supermarket|supermarkets","supermarked|supermarkedet|supermarkeder|supermarkederne"),
    SS_WORD(WP_STORE,4,"checkout|checkouts","kassebånd|kassebåndet|kasseapparat|kasseapparatet"),
    {WP_STORE,4,0,0,"shopping cart|shopping carts","indkøbsvogn|indkøbsvognen|indkøbsvogne|indkøbsvognene","trolley|cart|carts",NULL,NULL},
    SS_WORD(WP_STORE,4,"aisles|aisle","varegang|varegangen|varegange|varegangene"),
    SS_WORD(WP_STORE,3,"groceries","dagligvarer|købmandsvarer"),
    SS_WORD(WP_SHIP,4,"starship|spaceship","rumskib|rumskibet|rumskibe|rumskibene"),
    SS_WORD(WP_SHIP,4,"airlock|airlocks","luftsluse|luftslusen|luftsluser|luftsluserne"),
    SS_WORD(WP_SHIP,4,"reactor|reactors","reaktor|reaktoren|reaktorer|reaktorerne"),
    SS_WORD(WP_SHIP,4,"thrusters|thruster","manøvremotor|manøvremotoren|manøvremotorer|manøvremotorerne"),
    SS_WORD(WP_SHIP,4,"cockpit|cockpits","førerkabine|førerkabinen"),
    SS_WORD(WP_TEMPLE,4,"temple|temples","tempel|templet|templer|templerne"),
    {WP_TEMPLE,4,0,0,"altar|altars","alteret|altre|altrene",NULL,NULL,"alter"},
    SS_WORD(WP_TEMPLE,4,"incense","røgelse|røgelsen"),
    SS_WORD(WP_TEMPLE,3,"priests|priest","præst|præsten|præster|præsterne"),
    SS_WORD(WP_TEMPLE,3,"chanting|chants","messede|messende"),
    {WP_MAGIC,4,0,1,"incantation|incantations|spellcasting","trylleformular|trylleformularen|trylleformularer|trylleformularerne","spell|spells",NULL,NULL},
    SS_WORD(WP_MAGIC,4,"mana","mana"),
    SS_WORD(WP_MAGIC,4,"enchanted|enchantment","fortryllet|fortryllelse"),
    SS_WORD(WP_MAGIC,4,"runes|rune","rune|runen|runer|runerne"),
    SS_WORD(WP_MAGIC,3,"crystal|crystals","krystal|krystallen|krystaller|krystallerne"),
    SS_WORD(WP_MAGIC,4,"sorcery|witchcraft","trolddom|heksekunst")
};
#undef SS_WORD
#undef SS_WEATHER
enum { ST_SUGGEST_TERMS=sizeof(st_suggest_words)/sizeof(st_suggest_words[0]) };
typedef struct {
    unsigned first,last;
    int strength;
    char word[ST_SUGGEST_WORD]; // Only a matched lexicon form, never arbitrary text.
} StorySuggestHit;
// Locale-independent bounded decoding: malformed UTF-8 cannot become a
// partial word or cross a caption line. Only Danish non-ASCII letters match.
static inline unsigned st_suggest_cp(const unsigned char **p,const unsigned char *end){
    unsigned c=*(*p)++;
    if(c<128)return c;
    int n=c>=0xc2 && c<=0xdf?1:c>=0xe0 && c<=0xef?2:c>=0xf0 && c<=0xf4?3:0;
    if(!n)return 0xfffd;
    c&=(1u<<(6-n))-1;
    for(int i=0;i<n;i++){
        if(*p==end)return 0xfffd;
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
    return !(c==0xa0 || c==0xab || c==0xbb || c==0x1680 ||
             (c>=0x2000 && c<=0x206f) || c==0x3000 || c==0xfeff);
}
// Leave the separator after a token unconsumed so phrase matching can
// distinguish ordinary whitespace/hyphens from sentence punctuation.
static inline int st_suggest_token(const unsigned char **p,const unsigned char *end,
                                   char *word,const unsigned char **begin){
    int len=0,valid=1,started=0;
    while(*p<end){
        const unsigned char *next=*p;
        unsigned c=st_suggest_cp(&next,end);
        if(!st_suggest_wordchar(c)){
            if(started)break;
            *p=next;continue;
        }
        if(!started){if(begin)*begin=*p;started=1;}
        *p=next;
        if(c>='A' && c<='Z')c+=32;
        if(c==0xc6 || c==0xd8 || c==0xc5)c+=32;
        if(c<128 && len<ST_SUGGEST_WORD-1)word[len++]=(char)c;
        else if((c==0xe6 || c==0xf8 || c==0xe5) && len<ST_SUGGEST_WORD-2){
            word[len++]=(char)0xc3;word[len++]=(char)(0x80|(c&63));
        }else valid=0;
    }
    word[len]=0;
    return !started?0:valid && len?1:-1;
}
static inline int st_suggest_matches(const char *forms,const char *word){
    if(!forms)return 0;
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

static inline int st_suggest_number(const char *word){
    const char *p=word;
    while(*p>='0' && *p<='9')++p;
    if(p!=word && !*p)return 1;
    return st_suggest_matches("zero|one|two|three|four|five|six|seven|eight|nine|ten|eleven|twelve|thirteen|fourteen|fifteen|sixteen|seventeen|eighteen|nineteen|twenty|thirty|forty|fifty|sixty|seventy|eighty|ninety|hundred|thousand|nul|tre|fem|seks|syv|otte|ni|ti|elleve|tolv|tretten|fjorten|femten|seksten|sytten|atten|nitten|tyve|tredive|fyrre|halvtreds|tres|halvfjerds|firs|halvfems|hundrede|tusind",word);
}
static inline int st_suggest_stat(const char *word){
    return st_suggest_matches("strength|agility|dexterity|constitution|vitality|intelligence|wisdom|charisma|endurance|luck|perception|stamina|health|hp|mp|mana|experience|xp|level|armor|defense|defence|attack|damage|magic|spellpower|spell|spells|skill|skills|rune|runes|styrke|smidighed|udholdenhed|intelligens|visdom|karisma|held|helbred|niveau",word);
}
static inline int st_suggest_stat_unit(const char *word){
    return st_suggest_matches("points|point|slots|slot|score|value|max|maximum|plus|minus|pointtal|regeneration|regen|capacity|pool|resistance|power",word);
}
// Return the end of a recognized notification prefix, or the original
// pointer. Recognized character-sheet headers use the same trimming rules.
// All pointers refer to caller memory.
static inline const unsigned char *st_suggest_notice(const unsigned char *p,const unsigned char *end){
    const unsigned char *start=p,*after[6];
    char prefix[6][ST_SUGGEST_WORD]={{0}};
    for(int i=0;i<6;i++){
        int ok=st_suggest_token(&p,end,prefix[i],NULL);
        if(ok<=0)prefix[i][0]=0;
        after[i]=p;
        if(!ok)break;
        if(i==0 && !st_suggest_matches("level|quest|achievement|new|skill|you|system|character|stat|status|stats",prefix[0]))
            return start;
    }
    int offset=0;
    if(!strcmp(prefix[0],"system")){
        offset=1;
        if(st_suggest_matches("notification|message",prefix[1]))offset=2;
    }
    const char *x=prefix[offset],*y=prefix[offset+1];
    if((!strcmp(x,"character") && !strcmp(y,"sheet")) ||
       (!strcmp(x,"stat") && !strcmp(y,"block")) ||
       (!strcmp(x,"status") && !strcmp(y,"screen")) || !strcmp(x,"stats")){
        return after[offset+(!strcmp(x,"stats")?0:1)];
    }
    if((!strcmp(x,"level") && !strcmp(y,"up")) ||
       (!strcmp(x,"quest") && st_suggest_matches("complete|completed|accepted",y)) ||
       (!strcmp(x,"achievement") && !strcmp(y,"unlocked")) ||
       (!strcmp(x,"new") && !strcmp(y,"skill")) ||
       (!strcmp(x,"skill") && !strcmp(y,"acquired")))return after[offset+1];
    if(!strcmp(x,"you") && !strcmp(y,"have") &&
       !strcmp(prefix[offset+2],"reached") && !strcmp(prefix[offset+3],"level"))
        return after[offset+3];
    return start;
}
// Keep prose on the same caption line as a stat or notification. Return
// the start of its retained suffix (end means no evidence); language votes
// are counted over that same suffix. No transcript is retained or exported.
static inline const unsigned char *st_suggest_line_info(const unsigned char *p,const unsigned char *end,
                                                        unsigned *en,unsigned *da){
    for(;;){
        int notice=0,colon=0;
        // Strip explicit bracketed UI spans, then allow further notifications
        // or narration. No unbounded look-ahead; every iteration advances.
        for(;;){
            const unsigned char *after=st_suggest_notice(p,end);
            if(after==p)break;
            const unsigned char *q=p;
            while(q<after && (*q==' ' || *q=='\t'))++q;
            if(q<after && *q=='['){
                const unsigned char *close=(const unsigned char *)memchr(after,']',(size_t)(end-after));
                if(close){p=close+1;continue;}
            }
            q=after;
            while(q<end && (*q==' ' || *q=='\t'))++q;
            colon=q<end && *q==':';
            notice=1;
            p=after;
            break;
        }
        const unsigned char *start=p;
        char word[ST_SUGGEST_WORD];
        unsigned a=0,b=0;
        size_t tokens=0,structured=0,pairs=0,label_pos=0,pending=0;
        int state=0,initial=0,prose=0,trimmed=0;
        while(p<end){
            int ok=st_suggest_token(&p,end,word,NULL);
            if(!ok)break;
            size_t pos=tokens++;
            if(ok<0){state=0;continue;}
            if(state && st_suggest_number(word)){
                if(state==1){
                    structured+=pending+1;
                    ++pairs;
                    if(label_pos==0)initial=1;
                    state=2;
                }else ++structured; // 50/100, one hundred twenty, etc.
            }else if(state && (st_suggest_stat_unit(word) ||
                              (state==2 && !strcmp(word,"and")))){
                if(state==1)++pending;
                else ++structured;
            }else if(st_suggest_stat(word)){
                state=1;pending=1;label_pos=pos;
            }else state=0;

            // A stat-only leading sentence can share a caption with prose.
            // Trim it at a clear sentence break, not a decimal point, and
            // restart both language and place scoring on the remaining text.
            if(state==2 && structured==tokens && p<end &&
               (*p=='.' || *p==';' || *p=='!') &&
               p+1<end && (p[1]==' ' || p[1]=='\t')){
                ++p;trimmed=1;break;
            }
            if(st_suggest_matches("he|she|they|i|we|you|was|were|is|are|han|hun|jeg|var",word))prose=1;
            // Avoid words shared by both languages (notably "at", "her", "i").
            if(st_suggest_matches("the|and|of|was|he|she|they|were|with|this|that|from|their|his|you|to",word)){
                if(a<UINT_MAX)++a;
            }
            if(st_suggest_matches("og|det|en|han|hun|der|den|ikke|med|til|som|var|har|de|sig|et|på",word)){
                if(b<UINT_MAX)++b;
            }
        }
        if(trimmed)continue;
        // A compact notification may contain a dungeon/skill name. Long
        // unbracketed lines, or short prose continuations, retain their suffix.
        if(notice && tokens<=6 && (colon || !prose))return end;
        // Only matched label/value runs count towards list shape. Do not treat
        // an ordinary sentence starting "Level three of the dungeon..." or
        // containing two stat-like mentions as a stat block.
        if((pairs==1 && initial && tokens-structured<=1) ||
           (pairs>=2 && structured>=tokens-tokens/3))return end;
        if(en)*en=UINT_MAX-*en<a?UINT_MAX:*en+a;
        if(da)*da=UINT_MAX-*da<b?UINT_MAX:*da+b;
        return start;
    }
}
static inline const unsigned char *st_suggest_line_end(const unsigned char *p){
    const unsigned char *end=p;
    while(*end && *end!='\n' && *end!='\r')++end;
    return end;
}
static inline int st_suggest_language_cancel(const StorySegment *segments,size_t first,size_t end,StoryCancel cancel,void *arg){
    unsigned en=0,da=0;
    for(size_t i=first;i<end;i++){
        if(cancel && cancel(arg))return -1;
        const unsigned char *p=(const unsigned char *)segments[i].text;
        while(*p){
            const unsigned char *line=st_suggest_line_end(p);
            st_suggest_line_info(p,line,&en,&da);
            p=*line?line+1:line;
        }
    }
    // Require two more votes and at least twice as many. Keyword-only or
    // mixed-language windows use safe forms in both languages, never da_only.
    if(en>da && en-da>=2 && (uint64_t)en>=2ull*da)return SS_EN;
    if(da>en && da-en>=2 && (uint64_t)da>=2ull*en)return SS_DA;
    return SS_UNKNOWN;
}
static inline int st_suggest_language(const StorySegment *segments,size_t first,size_t end){
    return st_suggest_language_cancel(segments,first,end,NULL,NULL);
}
static inline int st_suggest_strength(const StorySuggestWord *w,const char *word,int lang){
    if((lang!=SS_DA && st_suggest_matches(w->en,word)) ||
       (lang!=SS_EN && st_suggest_matches(w->da,word)) ||
       (lang==SS_DA && st_suggest_matches(w->da_only,word)))return SS_ANCHOR;
    if((lang!=SS_DA && st_suggest_matches(w->en_weak,word)) ||
       (lang!=SS_EN && st_suggest_matches(w->da_weak,word)))return SS_WEAK;
    return 0;
}
static inline int st_suggest_match(StorySuggestHit *hits,const char *word,unsigned ms,int lang){
    int found=0;
    for(int i=0;i<ST_SUGGEST_TERMS;i++){
        int strength=st_suggest_strength(st_suggest_words+i,word,lang);
        if(!strength)continue;
        found=1;
        StorySuggestHit *h=hits+i;
        // A later anchor replaces earlier weak evidence of the same concept.
        // Weak hits never extend the first/last interval of a real anchor.
        if(strength>h->strength){
            h->strength=strength;h->first=ms;strcpy(h->word,word);
        }
        if(strength==h->strength)h->last=ms;
    }
    return found;
}
static inline int st_suggest_joinable(const unsigned char *p,const unsigned char *end){
    if(p==end)return 0;
    while(p<end){
        unsigned c=st_suggest_cp(&p,end);
        if(c!=' ' && c!='\t' && c!='-' && c!=0xa0 && c!=0x2010 && c!=0x2011)return 0;
    }
    return 1;
}
static inline void st_suggest_scan(StorySuggestHit *hits,const StorySegment *s,int lang){
    const unsigned char *p=(const unsigned char *)s->text;
    while(*p){
        const unsigned char *end=st_suggest_line_end(p);
        p=st_suggest_line_info(p,end,NULL,NULL);
        while(p<end){
            char word[ST_SUGGEST_WORD],nextword[ST_SUGGEST_WORD],phrase[ST_SUGGEST_WORD];
            if(st_suggest_token(&p,end,word,NULL)<=0)continue;
            const unsigned char *next=p,*begin=NULL;
            if(st_suggest_token(&next,end,nextword,&begin)>0 && st_suggest_joinable(p,begin)){
                size_t a=strlen(word),b=strlen(nextword);
                if(a+b+1<sizeof(phrase)){
                    memcpy(phrase,word,a);phrase[a]=' ';memcpy(phrase+a+1,nextword,b+1);
                    // Match longer forms first: a phrase is one concept,
                    // not two hits for its component words.
                    if(!strcmp(phrase,"spell out") || !strcmp(phrase,"spells out") ||
                       st_suggest_match(hits,phrase,s->start_ms,lang)){
                        p=next;continue;
                    }
                }
            }
            st_suggest_match(hits,word,s->start_ms,lang);
        }
        p=*end?end+1:end;
    }
}

typedef struct { int score,distinct,anchors,nonweather; unsigned first,last; } StorySuggestScore;
static inline int st_suggest_confidence(int score){return score>=20?100:score*5;}
static inline int st_suggest_sustained(const StorySuggestScore *s,const StorySuggestOptions *o){
    return s->anchors>=2 && s->distinct>=3 && s->last-s->first>=o->step_ms;
}
static inline int st_suggest_eligible(const StorySuggestScore *s,const StorySuggestOptions *o){
    return st_suggest_sustained(s,o) && st_suggest_confidence(s->score)>=o->min_confidence;
}
static inline void st_suggest_tally(StorySuggestHit *hits,StorySuggestScore *scores){
    for(int i=0;i<ST_SUGGEST_TERMS;i++)
        if(hits[i].strength==SS_ANCHOR)++scores[st_suggest_words[i].place].anchors;
    // In a fantasy context, spell/spells carry their full weight; otherwise
    // the English word can only support existing Magic anchors.
    if(scores[WP_MAGIC].anchors>=2)
        for(int i=0;i<ST_SUGGEST_TERMS;i++)
            if(st_suggest_words[i].spell && hits[i].strength==SS_WEAK){
                hits[i].strength=SS_ANCHOR;++scores[WP_MAGIC].anchors;
            }
    for(int i=0;i<ST_SUGGEST_TERMS;i++){
        const StorySuggestHit *h=hits+i;
        const StorySuggestWord *w=st_suggest_words+i;
        StorySuggestScore *s=scores+w->place;
        if(!h->strength)continue;
        if(h->strength==SS_WEAK){
            // Weak terms cannot start a location or extend its temporal
            // evidence. No repeat bonus on weak terms.
            if(s->anchors>=2){s->score++;s->distinct++;}
            continue;
        }
        // Only anchors establish the time range; repetition is capped at one.
        if(h->first<s->first)s->first=h->first;
        if(h->last>s->last)s->last=h->last;
        s->score+=w->weight+(h->last>h->first);
        s->distinct++;
        if(!w->weather)s->nonweather=1;
    }
}
static inline int st_suggest_window(const StorySegment *segments,size_t first,size_t end,
                                    const StorySuggestOptions *o,StoryProposal *out,StoryCancel cancel,void *arg){
    StorySuggestHit hits[ST_SUGGEST_TERMS]={0};
    StorySuggestScore scores[WP_COUNT]={0};
    for(int p=0;p<WP_COUNT;p++)scores[p].first=UINT_MAX;
    int lang=st_suggest_language_cancel(segments,first,end,cancel,arg);
    if(lang<0)return -1;
    for(size_t i=first;i<end;i++){
        if(cancel && cancel(arg))return -1;
        st_suggest_scan(hits,segments+i,lang);
    }
    st_suggest_tally(hits,scores);
    // Weather-only Mountain yields to a supported location.
    if(!scores[WP_PASS].nonweather)
        for(int p=0;p<WP_SILENCE;p++)
            if(p!=WP_PASS && st_suggest_eligible(scores+p,o)){
                scores[WP_PASS].score=0;break;
            }
    int best=-1,second=-1;
    for(int p=0;p<WP_SILENCE;p++){
        // A single dense mention cannot outweigh sustained evidence.
        if(!st_suggest_sustained(scores+p,o))continue;
        if(best<0 || scores[p].score>scores[best].score){
            second=best;best=p;
        }else if(second<0 || scores[p].score>scores[second].score)second=p;
    }
    if(best<0 || !st_suggest_eligible(scores+best,o) ||
       (scores[best].score-(second>=0?scores[second].score:0)<o->score_margin))return 0;
    // When two places have independent, sustained anchors, demand a much
    // clearer win. Demoting ambiguous words must not turn a mixed window
    // (e.g. alternating village and forest) into false certainty.
    for(int p=0;p<WP_SILENCE;p++)
        if(p!=best && st_suggest_eligible(scores+p,o) &&
           scores[best].score<2*scores[p].score)return 0;

    memset(out,0,sizeof(*out));
    out->ms=scores[best].first;
    out->place=best;
    out->confidence=st_suggest_confidence(scores[best].score);
    // Strong anchors first; table order breaks ties. Copy only matched
    // normalized lexicon forms (including fixed two-word phrases).
    unsigned char used[ST_SUGGEST_TERMS]={0};
    for(int j=0;j<ST_SUGGEST_EVIDENCE;j++){
        int pick=-1,rank=0;
        for(int i=0;i<ST_SUGGEST_TERMS;i++){
            if(used[i] || !hits[i].strength || st_suggest_words[i].place!=best)continue;
            int r=hits[i].strength==SS_ANCHOR?
                st_suggest_words[i].weight*2+(hits[i].last>hits[i].first):1;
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
static inline int story_suggest_cancel(const StorySegment *segments,size_t count,unsigned duration,
                                const unsigned *existing_ms,size_t existing_count,
                                const StorySuggestOptions *options,StoryProposal *out,size_t capacity,StoryCancel cancel,void *arg){
    StorySuggestOptions defaults=story_suggest_defaults();
    const StorySuggestOptions *o=options?options:&defaults;
    if((count && !segments) || (existing_count && !existing_ms) ||
       (capacity && !out) || capacity>INT_MAX || o->step_ms<1000 ||
       o->step_ms>o->window_ms/2 || o->min_scene_ms<o->step_ms ||
       o->min_confidence<1 || o->min_confidence>100 || o->score_margin<1)return -1;
    for(size_t i=0;i<count;i++){
        if(cancel && cancel(arg))return -1;
        if(!segments[i].text || segments[i].start_ms>=duration ||
           segments[i].end_ms<=segments[i].start_ms ||
           (i && segments[i].start_ms<segments[i-1].start_ms))return -1;
    }
    if(!count || !capacity)return 0;

    StoryProposal pending;
    int active=-1,have_pending=0,n=0;
    unsigned last_switch=0;
    size_t first=0,end=0;
    for(uint64_t w=0;w<duration;w+=o->step_ms){
        if(cancel && cancel(arg))return -1;
        while(first<count && segments[first].start_ms<w)first++;
        if(first==count)break;
        if(end<first)end=first;
        while(end<count && segments[end].start_ms<w+o->window_ms)end++;
        StoryProposal candidate;
        int found=st_suggest_window(segments,first,end,o,&candidate,cancel,arg);
        if(found<0)return -1;
        if(!found || candidate.place==active){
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
        int cue_nearby=0;
        for(size_t i=0;i<existing_count;i++){
            unsigned t=existing_ms[i],m=pending.ms;
            if((t>m?t-m:m-t)<=ST_SUGGEST_CUE_RADIUS){cue_nearby=1;break;}
        }
        if(!cue_nearby){
            out[n++]=pending;
            if((size_t)n==capacity)break;
        }
    }
    return n;
}

static inline int story_suggest(const StorySegment *segments,size_t count,unsigned duration,
                                const unsigned *existing_ms,size_t existing_count,
                                const StorySuggestOptions *options,StoryProposal *out,size_t capacity){
    return story_suggest_cancel(segments,count,duration,existing_ms,existing_count,options,out,capacity,NULL,NULL);
}
