// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "story_suggest.h"
#include <stdlib.h>

enum { ST_TRANSCRIPT_BYTES=32*1024*1024, ST_TRANSCRIPT_SEGMENTS=200000, ST_TRANSCRIPT_TEXT=4096 };
typedef enum { ST_TR_SRT,ST_TR_VTT,ST_TR_TSV } StoryTranscriptFormat;
typedef enum { ST_TR_OK,ST_TR_ENCODING,ST_TR_FORMAT,ST_TR_LIMIT,ST_TR_TIME,ST_TR_EDITION,
               ST_TR_MEMORY,ST_TR_CANCELLED,ST_TR_IO } StoryTranscriptError;
typedef struct {
    StorySegment *segments;
    size_t count,read,dropped_past_end,skipped_invalid,duplicates,truncated;
    StoryTranscriptError error;
} StoryTranscript;
static inline const char *story_transcript_message(StoryTranscriptError e){
    switch(e){
    case ST_TR_OK:return "Transcript read.";
    case ST_TR_ENCODING:return "Save the transcript as UTF-8.";
    case ST_TR_FORMAT:return "No valid cues or missing WEBVTT header.";
    case ST_TR_LIMIT:return "Transcript exceeds 32 MB or 200,000 cues.";
    case ST_TR_TIME:return "Transcript timestamp exceeds the supported range.";
    case ST_TR_EDITION:return "This transcript does not seem to match this edition of the book.";
    case ST_TR_MEMORY:return "Not enough memory to read this transcript.";
    case ST_TR_CANCELLED:return "Cancelled.";
    default:return "Could not read the local transcript.";
    }
}
static inline void story_transcript_free(StoryTranscript *r){
    for(size_t i=0;i<r->count;i++)free((void*)r->segments[i].text);
    free(r->segments);r->segments=NULL;r->count=0;
}
static inline int st_tr_cancel(StoryCancel cancel,void *arg){return cancel && cancel(arg);}
static inline unsigned st_tr_utf8(const unsigned char *p,size_t n){
    if(!n || !p[0])return 0;
    if(p[0]<128)return 1;
    unsigned k=p[0]>=0xc2 && p[0]<=0xdf?2:p[0]>=0xe0 && p[0]<=0xef?3:p[0]>=0xf0 && p[0]<=0xf4?4:0;
    if(!k || n<k)return 0;
    for(unsigned i=1;i<k;i++)if((p[i]&0xc0)!=0x80)return 0;
    if((p[0]==0xe0 && p[1]<0xa0)||(p[0]==0xed && p[1]>=0xa0)||
       (p[0]==0xf0 && p[1]<0x90)||(p[0]==0xf4 && p[1]>=0x90))return 0;
    return k;
}
static inline unsigned st_tr_encode(char *p,unsigned c){
    if(c<128){p[0]=(char)c;return 1;}
    if(c<2048){p[0]=(char)(0xc0|(c>>6));p[1]=(char)(0x80|(c&63));return 2;}
    if(c<65536){p[0]=(char)(0xe0|(c>>12));p[1]=(char)(0x80|((c>>6)&63));p[2]=(char)(0x80|(c&63));return 3;}
    p[0]=(char)(0xf0|(c>>18));p[1]=(char)(0x80|((c>>12)&63));p[2]=(char)(0x80|((c>>6)&63));p[3]=(char)(0x80|(c&63));return 4;
}
static inline char *st_tr_decode(const unsigned char *p,size_t n,StoryTranscriptError *e,StoryCancel cancel,void *arg){
    int le=n>=2 && p[0]==255 && p[1]==254,be=n>=2 && p[0]==254 && p[1]==255;
    size_t i=le||be?2:n>=3 && p[0]==239 && p[1]==187 && p[2]==191?3:0,j=0;
    char *buf=(char*)malloc((le||be?n/2*3:n)+1);
    if(!buf){*e=ST_TR_MEMORY;return NULL;}
    size_t checked=0;
    while(i<n){
        if(i>=checked){checked=i+65536;if(st_tr_cancel(cancel,arg)){*e=ST_TR_CANCELLED;goto fail;}}
        if(le||be){
            if(n-i<2)goto invalid;
            unsigned c=le?p[i]|(unsigned)p[i+1]<<8:(unsigned)p[i]<<8|p[i+1];i+=2;
            if(c>=0xd800 && c<=0xdbff){
                if(n-i<2)goto invalid;
                unsigned d=le?p[i]|(unsigned)p[i+1]<<8:(unsigned)p[i]<<8|p[i+1];i+=2;
                if(d<0xdc00 || d>0xdfff)goto invalid;
                c=0x10000+((c-0xd800)<<10)+(d-0xdc00);
            }else if(c>=0xdc00 && c<=0xdfff)goto invalid;
            if(!c)goto invalid;
            j+=st_tr_encode(buf+j,c);
        }else{
            unsigned k=st_tr_utf8(p+i,n-i);if(!k)goto invalid;
            memcpy(buf+j,p+i,k);i+=k;j+=k;
        }
    }
    buf[j]=0;return buf;
invalid:*e=ST_TR_ENCODING;
fail:free(buf);return NULL;
}
static inline int st_tr_space(char c){return c==' ' || c=='\t';}
static inline char *st_tr_line(char **p){
    if(!**p)return NULL;
    char *s=*p,*q=s;while(*q && *q!='\r' && *q!='\n')q++;
    if(*q){char c=*q;*q++=0;if(c=='\r' && *q=='\n')q++;}
    *p=q;return s;
}
static inline int st_tr_blank(const char *p){while(st_tr_space(*p))p++;return !*p;}
// Defer a numeric-only SRT line until we know if it is the next cue index.
static inline int st_tr_index(const char *p){
    while(st_tr_space(*p))p++;
    if(*p<'0' || *p>'9')return 0;
    while(*p>='0' && *p<='9')p++;
    return st_tr_blank(p);
}
static inline int st_tr_prefix(const char *p,const char *s){
    size_t n=strlen(s);return !strncmp(p,s,n) && (!p[n] || st_tr_space(p[n]));
}
// -1 overflow, 0 malformed, 1 valid. Keep parsing after overflow to distinguish
// nonnumeric labels from timestamps; never multiply an unbounded value.
static inline int st_tr_digits(const char **p,unsigned *v,unsigned *digits){
    unsigned n=0,k=0;int over=0;
    while(**p>='0' && **p<='9'){
        unsigned d=(unsigned)(*(*p)++-'0');k++;
        if(n>(UINT_MAX-d)/10)over=1;else if(!over)n=n*10+d;
    }
    *v=n;*digits=k;return over?-1:k?1:0;
}
static inline int st_tr_stamp(const char **p,StoryTranscriptFormat f,unsigned *ms){
    unsigned a,b,c=0,d,k,h=0;int r=st_tr_digits(p,&a,&k);
    if(r<=0)return r;
    if(f==ST_TR_TSV){*ms=a;return 1;}
    if(k<2 || **p!=':')return 0;
    (*p)++;
    r=st_tr_digits(p,&b,&k);if(r<=0)return r;if(k!=2 || b>=60)return 0;
    if(**p==':'){
        (*p)++;h=a;a=b;r=st_tr_digits(p,&b,&k);
        if(r<=0)return r;
        if(k!=2 || b>=60)return 0;
    }else if(f!=ST_TR_VTT || a>=60)return 0;
    if(**p!='.' && (f!=ST_TR_SRT || **p!=','))return 0;
    (*p)++;r=st_tr_digits(p,&d,&k);if(r<=0)return r;
    if(k!=3)return 0;
    c=d;uint64_t t=((uint64_t)h*3600+a*60+b)*1000+c;
    if(t>UINT_MAX)return -1;
    *ms=(unsigned)t;return 1;
}
static inline int st_tr_timing(const char *p,StoryTranscriptFormat f,unsigned *a,unsigned *b,const char **text){
    while(st_tr_space(*p) && f!=ST_TR_TSV)p++;
    int r=st_tr_stamp(&p,f,a);if(r<=0)return r;
    if(f==ST_TR_TSV){if(*p!='\t')return 0;p++;}
    else{while(st_tr_space(*p))p++;if(strncmp(p,"-->",3))return 0;p+=3;while(st_tr_space(*p))p++;}
    r=st_tr_stamp(&p,f,b);if(r<=0)return r;
    if(f==ST_TR_TSV){if(*p!='\t')return 0;*text=p+1;}
    else if(*p && (f!=ST_TR_VTT || !st_tr_space(*p)) && !st_tr_blank(p))return 0;
    return 1;
}
typedef struct {char text[ST_TRANSCRIPT_TEXT+1];size_t n;int truncated;} StTrText;
static inline void st_tr_append(StTrText *t,const char *p,size_t n){
    if(t->truncated)return;
    if(n>ST_TRANSCRIPT_TEXT-t->n){t->truncated=1;return;}
    memcpy(t->text+t->n,p,n);t->n+=n;t->text[t->n]=0;
}
static inline int st_tr_tag(const char *p){
    if(*p=='/')p++;
    if(*p>='0' && *p<='9')return 1; // VTT inline timestamp
    return ((*p=='i'||*p=='b'||*p=='u'||*p=='v'||*p=='c') && (p[1]=='>'||p[1]=='.'||st_tr_space(p[1]))) ||
           (!strncmp(p,"font",4) && (p[4]=='>'||st_tr_space(p[4])));
}
// Decode a bounded numeric XML/HTML entity without guessing encodings,
// introducing NUL bytes, or accepting invalid Unicode scalar values.
static inline size_t st_tr_numeric_entity(const char *p,char out[4],unsigned *bytes){
    if(p[0]!='&' || p[1]!='#')return 0;
    const char *q=p+2;unsigned base=10,c=0,digits=0;
    if(*q=='x' || *q=='X'){base=16;q++;}
    while(*q && *q!=';'){
        unsigned d=*q>='0' && *q<='9'?(unsigned)(*q-'0'):
                   *q>='a' && *q<='f'?(unsigned)(*q-'a'+10):
                   *q>='A' && *q<='F'?(unsigned)(*q-'A'+10):16;
        if(++digits>16 || d>=base || c>(0x10ffffu-d)/base)return 0;
        c=c*base+d;q++;
    }
    if(*q!=';' || !digits || !c || (c>=0xd800 && c<=0xdfff))return 0;
    if(c<32 || (c>=127 && c<=160))c=' ';
    *bytes=st_tr_encode(out,c);return (size_t)(q+1-p);
}
static inline void st_tr_text(StTrText *t,const char *p){
    if(t->n && *p)st_tr_append(t," ",1);
    static const char *const entities[]={"&amp;","&lt;","&gt;","&quot;","&apos;","&nbsp;"};
    static const char values[]="&<>\"' ";
    // Do not repeatedly search a malformed tail for a terminator.
    const char *no_angle=NULL,*no_brace=NULL,*end=p+strlen(p);
    while(*p && !t->truncated){
        if(*p=='<' && !no_angle && st_tr_tag(p+1)){
            const char *q=strchr(p,'>');if(q){p=q+1;continue;}no_angle=p;
        }
        if(p[0]=='{' && p[1]=='\\' && !no_brace){
            const char *q=strchr(p,'}');if(q){p=q+1;continue;}no_brace=p;
        }
        if(*p=='&'){
            int found=0;for(size_t i=0;i<sizeof(entities)/sizeof(*entities);i++){
                size_t n=strlen(entities[i]);if(!strncmp(p,entities[i],n)){st_tr_append(t,values+i,1);p+=n;found=1;break;}
            }
            if(found)continue;
            char decoded[4];unsigned bytes=0;
            size_t n=st_tr_numeric_entity(p,decoded,&bytes);
            if(n){st_tr_append(t,decoded,bytes);p+=n;continue;}
        }
        unsigned n=st_tr_utf8((const unsigned char*)p,(size_t)(end-p));
        if(!n)break;st_tr_append(t,p,n);p+=n;
    }
}
typedef struct {StorySegment seg;size_t ordinal;uint64_t hash;} StTrRow;
static inline int st_tr_order(const void *a,const void *b){
    const StTrRow *x=(const StTrRow*)a,*y=(const StTrRow*)b;
    if(x->seg.start_ms!=y->seg.start_ms)return x->seg.start_ms<y->seg.start_ms?-1:1;
    return x->ordinal<y->ordinal?-1:x->ordinal>y->ordinal;
}
static inline int st_tr_dedup(const void *a,const void *b){
    const StTrRow *x=(const StTrRow*)a,*y=(const StTrRow*)b;
    if(x->seg.start_ms!=y->seg.start_ms)return x->seg.start_ms<y->seg.start_ms?-1:1;
    if(x->seg.end_ms!=y->seg.end_ms)return x->seg.end_ms<y->seg.end_ms?-1:1;
    if(x->hash!=y->hash)return x->hash<y->hash?-1:1;
    int c=strcmp(x->seg.text,y->seg.text);return c?c:st_tr_order(a,b);
}
static inline int st_tr_add(StoryTranscript *r,StTrRow **rows,size_t *n,size_t *cap,unsigned a,unsigned b,StTrText *t){
    if(++r->read>ST_TRANSCRIPT_SEGMENTS){r->error=ST_TR_LIMIT;return 0;}
    if(b<=a || st_tr_blank(t->text)){r->skipped_invalid++;return 1;}
    if(*n==*cap){
        size_t next=*cap?*cap*2:256;if(next>ST_TRANSCRIPT_SEGMENTS)next=ST_TRANSCRIPT_SEGMENTS;
        StTrRow *p=(StTrRow*)realloc(*rows,next*sizeof(**rows));
        if(!p){r->error=ST_TR_MEMORY;return 0;}*rows=p;*cap=next;
    }
    char *s=(char*)malloc(t->n+1);if(!s){r->error=ST_TR_MEMORY;return 0;}
    memcpy(s,t->text,t->n+1);uint64_t hash=14695981039346656037ULL;
    for(size_t i=0;i<t->n;i++)hash=(hash^(unsigned char)s[i])*1099511628211ULL;
    StTrRow row={{a,b,s},*n,hash};(*rows)[(*n)++]=row;
    if(t->truncated)r->truncated++;
    return 1;
}
static inline StoryTranscript story_transcript_parse(const void *data,size_t bytes,StoryTranscriptFormat f,
                                                   unsigned duration,StoryCancel cancel,void *arg){
    StoryTranscript r={0};StTrRow *rows=NULL;size_t n=0,cap=0;
    if(bytes>ST_TRANSCRIPT_BYTES){r.error=ST_TR_LIMIT;return r;}
    if(!data || !bytes || !duration || f<ST_TR_SRT || f>ST_TR_TSV){r.error=ST_TR_FORMAT;return r;}
    char *buf=st_tr_decode((const unsigned char*)data,bytes,&r.error,cancel,arg);
    if(!buf)return r;
    char *cursor=buf,*line=st_tr_line(&cursor);
    if(f==ST_TR_VTT){
        if(!line || !st_tr_prefix(line,"WEBVTT")){r.error=ST_TR_FORMAT;goto finish;}
        // Some exporters omit the empty line after WEBVTT. Do not consume
        // the first timing line (or a special block) as header metadata.
        while((line=st_tr_line(&cursor)) && !st_tr_blank(line)){
            if(st_tr_cancel(cancel,arg)){r.error=ST_TR_CANCELLED;goto finish;}
            if(strstr(line,"-->") || st_tr_prefix(line,"NOTE") ||
               st_tr_prefix(line,"STYLE") || st_tr_prefix(line,"REGION"))break;
        }
    }
    while(line){
        if(st_tr_cancel(cancel,arg)){r.error=ST_TR_CANCELLED;goto finish;}
        if(st_tr_blank(line)){line=st_tr_line(&cursor);continue;}
        if(f==ST_TR_VTT && (st_tr_prefix(line,"NOTE")||st_tr_prefix(line,"STYLE")||st_tr_prefix(line,"REGION"))){
            while((line=st_tr_line(&cursor)) && !st_tr_blank(line)){}
            continue;
        }
        unsigned a=0,b=0;const char *payload=NULL;StTrText t={0};
        int ok=0;
        if(f==ST_TR_TSV)ok=st_tr_timing(line,f,&a,&b,&payload);
        else{
            // The first non-timing line may be an arbitrary cue identifier.
            if(strstr(line,"-->"))ok=st_tr_timing(line,f,&a,&b,&payload);
            else{
                line=st_tr_line(&cursor);
                if(line && !st_tr_blank(line) && strstr(line,"-->"))ok=st_tr_timing(line,f,&a,&b,&payload);
            }
        }
        if(ok<0){r.error=ST_TR_TIME;goto finish;}
        if(f==ST_TR_TSV){
            if(ok)st_tr_text(&t,payload);
            line=st_tr_line(&cursor);
        }else if(line && !st_tr_blank(line)){
            char *index=NULL;
            while((line=st_tr_line(&cursor)) && !st_tr_blank(line)){
                if(st_tr_cancel(cancel,arg)){r.error=ST_TR_CANCELLED;goto finish;}
                // Recover a missing blank separator, even after truncated
                // text or an invalid cue. The outer loop owns this timing line.
                if(strstr(line,"-->")){
                    unsigned next_a,next_b;const char *unused=NULL;
                    int next=st_tr_timing(line,f,&next_a,&next_b,&unused);
                    if(next<0){r.error=ST_TR_TIME;goto finish;}
                    if(next){index=NULL;break;}
                }
                if(index && ok)st_tr_text(&t,index);
                index=NULL;
                if(f==ST_TR_SRT && st_tr_index(line))index=line;
                else if(ok)st_tr_text(&t,line);
            }
            // A standalone number elsewhere is spoken text, not an index.
            if(index && ok)st_tr_text(&t,index);
        }
        if(!ok){if(++r.read>ST_TRANSCRIPT_SEGMENTS){r.error=ST_TR_LIMIT;goto finish;}r.skipped_invalid++;}
        else if(!st_tr_add(&r,&rows,&n,&cap,a,b,&t))goto finish;
    }
    if(!n){r.error=ST_TR_FORMAT;goto finish;}
    qsort(rows,n,sizeof(*rows),st_tr_dedup);
    {
        size_t kept=0;
        for(size_t i=0;i<n;i++){
            if(kept && rows[kept-1].seg.start_ms==rows[i].seg.start_ms &&
               rows[kept-1].seg.end_ms==rows[i].seg.end_ms && rows[kept-1].hash==rows[i].hash &&
               !strcmp(rows[kept-1].seg.text,rows[i].seg.text)){free((void*)rows[i].seg.text);r.duplicates++;}
            else rows[kept++]=rows[i];
        }
        n=kept;
    }
    qsort(rows,n,sizeof(*rows),st_tr_order);
    for(size_t i=0;i<n;i++){
        if(st_tr_cancel(cancel,arg)){r.error=ST_TR_CANCELLED;goto finish;}
        if(rows[i].seg.start_ms>=duration)r.dropped_past_end++;
        if((uint64_t)rows[i].seg.end_ms>(uint64_t)duration+120000)r.error=ST_TR_EDITION;
    }
    if(r.dropped_past_end*20>n)r.error=ST_TR_EDITION;
    if(r.error)goto finish;
    r.count=n-r.dropped_past_end;
    r.segments=(StorySegment*)malloc(r.count*sizeof(*r.segments));
    if(!r.segments){r.count=0;r.error=ST_TR_MEMORY;goto finish;}
    for(size_t i=0;i<r.count;i++){r.segments[i]=rows[i].seg;rows[i].seg.text=NULL;}
finish:
    for(size_t i=0;i<n;i++)free((void*)rows[i].seg.text);
    free(rows);free(buf);return r;
}
