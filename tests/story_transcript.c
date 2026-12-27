// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/story_transcript.h"
#include "../src/story_proposal.h"
#include <assert.h>
#include <stdio.h>
#define LEN(a) (sizeof(a)/sizeof((a)[0]))
static StoryTranscript parse(const char *s,StoryTranscriptFormat f,unsigned duration){
    return story_transcript_parse(s,strlen(s),f,duration,NULL,NULL);
}
static void error(StoryTranscript r,StoryTranscriptError e){
    assert(r.error==e && !r.count && !r.segments);
    story_transcript_free(&r);
}
static void encoding(void){
    const char *s="0\t2000\ttræet 😀\r";
    StoryTranscript r=parse(s,ST_TR_TSV,3000);
    assert(!r.error && r.count==1 && !strcmp(r.segments[0].text,"træet 😀"));story_transcript_free(&r);
    r=parse("\xef\xbb\xbf""0\t2000\ttræet",ST_TR_TSV,3000);assert(!r.error && r.count==1);story_transcript_free(&r);
    // BOM, non-ASCII BMP character and a surrogate pair in each byte order.
    const unsigned short u[]={0xfeff,'0','\t','2','0','0','0','\t','t','r',0x00e6,0xd83d,0xde00};
    for(int be=0;be<2;be++){
        unsigned char bytes[2*LEN(u)];
        for(size_t i=0;i<LEN(u);i++){bytes[2*i+be]=(unsigned char)u[i];bytes[2*i+1-be]=(unsigned char)(u[i]>>8);}
        r=story_transcript_parse(bytes,sizeof(bytes),ST_TR_TSV,3000,NULL,NULL);
        assert(!r.error && r.count==1 && !strcmp(r.segments[0].text,"træ😀"));story_transcript_free(&r);
        error(story_transcript_parse(bytes,sizeof(bytes)-1,ST_TR_TSV,3000,NULL,NULL),ST_TR_ENCODING);
    }
    error(parse("0\t1000\t\xe6",ST_TR_TSV,3000),ST_TR_ENCODING);
    error(parse("0\t1000\t\xc0\x80",ST_TR_TSV,3000),ST_TR_ENCODING);
    error(parse("0\t1000\t\xed\xa0\x80",ST_TR_TSV,3000),ST_TR_ENCODING);
    const char nul[]="0\t1000\tx\0y";
    error(story_transcript_parse(nul,sizeof(nul)-1,ST_TR_TSV,3000,NULL,NULL),ST_TR_ENCODING);
}
static void subtitles(void){
    StoryTranscript r=parse("\r\n12\r\n00:00:02,001 --> 00:00:03,000\r\n<i>Two</i>\rNext\r\r"
        "00:00:00,000 --> 00:00:01,000\n<b>First</b> {\\an8}<font color=\"red\">line</font>\n\n\n"
        "700\n00:00:04,000 --> 00:00:05,000\n<u>Last</u>",ST_TR_SRT,6000);
    assert(!r.error && r.count==3 && r.read==3);
    assert(r.segments[0].start_ms==0 && !strcmp(r.segments[0].text,"First line"));
    assert(r.segments[1].start_ms==2001 && !strcmp(r.segments[1].text,"Two Next"));
    assert(!strcmp(r.segments[2].text,"Last"));story_transcript_free(&r);
    r=parse("WEBVTT demo\nKind: captions\n\nNOTE ignore\n00:00.000 --> 00:04.000\nfalse\n\nSTYLE\n::cue {color:red}\n\nREGION\nid:foo\n\n"
        "cue-id\n00:01.000 --> 00:04.000 align:start position:10%\n<v Speaker><c.class><00:01:02.000>Text &amp; &lt; &gt; &quot; &#39; &nbsp;X</c></v>\n\n"
        "100:00:00.000 --> 100:00:01.000\nLong book",ST_TR_VTT,360001000);
    assert(!r.error && r.count==2 && !strcmp(r.segments[0].text,"Text & < > \" '  X"));
    assert(r.segments[1].start_ms==360000000);story_transcript_free(&r);
    error(parse("00:01.000 --> 00:04.000\nhello",ST_TR_VTT,5000),ST_TR_FORMAT);
    r=parse("1193:02:47,294 --> 1193:02:47,295\nLast millisecond",ST_TR_SRT,UINT_MAX);
    assert(!r.error && r.count==1 && r.segments[0].end_ms==UINT_MAX);story_transcript_free(&r);
    error(parse("1193:02:47,296 --> 1193:02:48,000\ntoo long",ST_TR_SRT,UINT_MAX),ST_TR_TIME);
    error(parse("4294967296\t4294967299\tx",ST_TR_TSV,UINT_MAX),ST_TR_TIME);
    r=parse("0\t1000\tvalid\n2000\t1000\treversed\n2000\t2000\tzero\ninvalid\n",ST_TR_TSV,5000);
    assert(!r.error && r.count==1 && r.skipped_invalid==3);story_transcript_free(&r);
}
static void messy_subtitles(void){
    // No blank separators: recover the exact times, without leaking indices
    // or timestamps into the earlier cue. Both numbered and index-free SRT.
    StoryTranscript r=parse("1\n00:00:01,000 --> 00:00:03,000\nThe tavern.\n2\n"
        "00:00:05,000 --> 00:00:07,000\nThe forest.",ST_TR_SRT,8000);
    assert(!r.error && r.count==2 && r.read==2 && !r.skipped_invalid);
    assert(r.segments[0].start_ms==1000 && r.segments[0].end_ms==3000 &&
           !strcmp(r.segments[0].text,"The tavern."));
    assert(r.segments[1].start_ms==5000 && r.segments[1].end_ms==7000 &&
           !strcmp(r.segments[1].text,"The forest."));story_transcript_free(&r);
    const char *late="00:00:01.000 --> 00:00:03.000\r\n42\r\nHe counted.\r\n"
        "00:10:00.001 --> 00:10:02.000\r\nThe crypt.\r\n99";
    r=parse(late,ST_TR_SRT,603000);
    assert(!r.error && r.count==2 && !r.skipped_invalid);
    assert(!strcmp(r.segments[0].text,"42 He counted.") &&
           r.segments[1].start_ms==600001 && !strcmp(r.segments[1].text,"The crypt. 99"));
    story_transcript_free(&r);
    error(parse(late,ST_TR_SRT,5000),ST_TR_EDITION);
    r=parse("1\n00:00:01,000 --> 00:00:01,000\n2\n00:00:05,000 --> 00:00:07,000\nForest",
        ST_TR_SRT,8000);
    assert(!r.error && r.read==2 && r.count==1 && r.skipped_invalid==1 &&
           r.segments[0].start_ms==5000);story_transcript_free(&r);
    error(parse("00:00:01,000 --> 00:00:03,000\nTavern\n2\n1194:00:00,000 --> 1194:00:01,000\nCrypt",
        ST_TR_SRT,UINT_MAX),ST_TR_TIME);
    r=parse("WEBVTT\n00:00:01.000 --> 00:00:03.000\nThe tavern.\n\n"
        "00:05.000 --> 00:07.000\nThe forest.",ST_TR_VTT,8000);
    assert(!r.error && r.count==2 && r.read==2 && !r.skipped_invalid &&
           r.segments[0].start_ms==1000 && !strcmp(r.segments[0].text,"The tavern.") &&
           r.segments[1].start_ms==5000);story_transcript_free(&r);
    r=parse("WEBVTT\nKind: captions\nNOTE timing inside comment\n00:01.000 --> 00:02.000\nIgnore\n\n"
        "first-id\n00:03.000 --> 00:04.000\nForest",ST_TR_VTT,5000);
    assert(!r.error && r.count==1 && r.segments[0].start_ms==3000);story_transcript_free(&r);
    r=parse("0\t1000\tinn&apos;s inn&#8217;s inn&#x2019;s &#x1F600; &#160;x &#0; &#xD800; &#1114112;",
        ST_TR_TSV,2000);
    assert(!r.error && r.count==1 &&
           !strcmp(r.segments[0].text,"inn's inn’s inn’s 😀  x &#0; &#xD800; &#1114112;"));
    story_transcript_free(&r);
}
static void order_edition_limits(void){
    StoryTranscript r=parse("20\t400\tz\n0\t500\tfirst\n20\t400\ta\n20\t400\tz\n20\t500\tz\n",ST_TR_TSV,1000);
    assert(!r.error && r.count==4 && r.duplicates==1);
    assert(!strcmp(r.segments[0].text,"first") && !strcmp(r.segments[1].text,"z") &&
           !strcmp(r.segments[2].text,"a") && r.segments[3].end_ms==500);story_transcript_free(&r);
    char many[2048]="";size_t n=0;
    for(unsigned i=0;i<19;i++)n+=(size_t)sprintf(many+n,"%u\t%u\tx\n",i,i+1);
    strcpy(many+n,"100\t101\tpast");r=parse(many,ST_TR_TSV,100);
    assert(!r.error && r.count==19 && r.dropped_past_end==1);story_transcript_free(&r);
    strcat(many,"\n101\t102\tpast");error(parse(many,ST_TR_TSV,100),ST_TR_EDITION);
    error(parse("0\t120101\tx",ST_TR_TSV,100),ST_TR_EDITION);
    r=parse("0\t120100\tx",ST_TR_TSV,100);assert(!r.error && r.count==1);story_transcript_free(&r);
    error(story_transcript_parse("x",ST_TRANSCRIPT_BYTES+1u,ST_TR_TSV,100,NULL,NULL),ST_TR_LIMIT);
    char longtext[ST_TRANSCRIPT_TEXT+64];strcpy(longtext,"0\t1\t");
    memset(longtext+4,'x',ST_TRANSCRIPT_TEXT-1);strcpy(longtext+4+ST_TRANSCRIPT_TEXT-1,"😀 tail");
    r=parse(longtext,ST_TR_TSV,100);
    assert(!r.error && r.count==1 && r.truncated==1 && strlen(r.segments[0].text)==ST_TRANSCRIPT_TEXT-1);story_transcript_free(&r);
    size_t bytes=(ST_TRANSCRIPT_SEGMENTS+1u)*6u;
    char *large=(char*)malloc(bytes);assert(large);
    for(size_t i=0;i<bytes;i+=6)memcpy(large+i,"0\t1\tx\n",6);
    error(story_transcript_parse(large,bytes,ST_TR_TSV,100,NULL,NULL),ST_TR_LIMIT);free(large);
}
static unsigned rng=12345;
static unsigned random_number(void){rng=rng*1664525u+1013904223u;return rng;}
static int cancel(void *p){return ++*(unsigned*)p>=2;}
static void mutations(void){
    const char *seeds[]={"WEBVTT\n00:01.000 --> 00:02.000\n<v x>forest &amp; trees &#x2019;\n00:03.000 --> 00:04.000\ncrypt\n",
        "5\r\n00:00:01,000 --> 00:01:00,000\r\n{\\an8}<i>snow</i>\r\n6\r\n00:01:01.000 --> 00:01:02.000\r\nforest",
        "0\t1000\tthe tavern\n19999999999999999999999999999999999999999\t123\tx\n"};
    for(unsigned i=0;i<6000;i++){
        unsigned f=i%3;const char *s=seeds[f];unsigned char buf[128];size_t n=strlen(s);
        memcpy(buf,s,n);
        if(i%4==0)n=random_number()%(n+1);
        else if(i%4==1 && n)buf[random_number()%n]^=(unsigned char)(1u<<(random_number()%8));
        else if(i%4==2 && n)buf[random_number()%n]=0;
        else{n=sizeof(buf);memset(buf,(int)(random_number()%256),n);}
        StoryTranscript r=story_transcript_parse(buf,n,(StoryTranscriptFormat)(f==0?ST_TR_VTT:f==1?ST_TR_SRT:ST_TR_TSV),90000,NULL,NULL);
        assert(!r.error || (!r.count && !r.segments));
        for(size_t j=0;j<r.count;j++){
            assert(r.segments[j].start_ms<r.segments[j].end_ms && r.segments[j].start_ms<90000);
            assert(!j || r.segments[j-1].start_ms<=r.segments[j].start_ms);
            assert(strlen(r.segments[j].text)<=ST_TRANSCRIPT_TEXT);
        }
        story_transcript_free(&r);
    }
    unsigned calls=0;
    error(story_transcript_parse(seeds[2],strlen(seeds[2]),ST_TR_TSV,90000,cancel,&calls),ST_TR_CANCELLED);
}
static void accept(void){
    StoryProposal p[4]={0};StoryTimeline s={0};unsigned duration=30000000;
    p[0].ms=1000;p[0].place=WP_TAVERN;p[0].confidence=100;
    p[1]=p[0];p[1].ms=32000;
    assert(story_discard_matches(31000,WP_TAVERN,p));
    assert(!story_discard_matches(32000,WP_TAVERN,p) && !story_discard_matches(1000,WP_FOREST,p));
    StoryTags defaults=story_proposal_tags(&s,p);assert(defaults.mood==0 && defaults.energy==50 && defaults.style==0);
    for(int i=0;i<127;i++){
        StoryCue q={(unsigned)i*120000u+1000u,{WP_FOREST,2,70,3},12,13};
        assert(story_put(&s,q,duration)==i);
    }
    p[1].ms=1000+127u*120000u;p[2]=p[1];p[2].ms+=120000;
    p[3]=p[2];p[3].ms+=120000;p[3].confidence=84;
    StoryCue original=s.cues[0];
    StoryAcceptResult r=story_accept_proposals(&s,duration,p,NULL,LEN(p),85);
    assert(r.accepted==1 && r.existing==1 && r.full==1 && s.count==128);
    assert(!memcmp(&s.cues[0],&original,sizeof(original)) && s.cues[127].tags.place==WP_TAVERN &&
           s.cues[127].tags.mood==2 && s.cues[127].tags.energy==70 && s.cues[127].tags.style==3 &&
           !s.cues[127].music && !s.cues[127].bed);
}
int main(void){
    encoding();subtitles();messy_subtitles();order_edition_limits();mutations();accept();
    puts("PASS transcript encodings, subtitle formats and missing separators, entities, ordering, edition guard, limits, mutations and safe acceptance");
    return 0;
}
