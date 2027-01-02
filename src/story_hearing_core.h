// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>
#include <sstream>
#include <limits>
#include "story_transcript.h"

namespace hearing {
constexpr unsigned chunk_ms=600000, overlap_ms=3000;
constexpr size_t whisper_window_samples=28*16000, speech_gap_samples=16000;
struct AudioRange { size_t start,end; };
// Preserve original sample offsets. Coalesce only nearby speech, leaving long
// non-speech gaps out; never feed more than 28 s into one Whisper call.
inline std::vector<AudioRange> speech_windows(std::vector<AudioRange> regions,size_t samples){
    std::sort(regions.begin(),regions.end(),[](auto a,auto b){return a.start<b.start;});
    std::vector<AudioRange> unioned,out;
    for(auto r:regions){
        r.start=std::min(r.start,samples);r.end=std::min(r.end,samples);
        if(r.start>=r.end)continue;
        if(!unioned.empty()&&r.start<=unioned.back().end)
            unioned.back().end=std::max(unioned.back().end,r.end);
        else unioned.push_back(r);
    }
    for(auto r:unioned){
        if(!out.empty()&&r.start-out.back().end<=speech_gap_samples&&r.end-out.back().start<=whisper_window_samples){
            out.back().end=r.end;continue;
        }
        // VAD padding can produce a region slightly longer than its limit.
        while(r.end-r.start>whisper_window_samples){
            out.push_back({r.start,r.start+whisper_window_samples});r.start+=whisper_window_samples;
        }
        out.push_back(r);
    }
    return out;
}
struct Chunk { unsigned file, start, end, offset; };
struct Speech { unsigned start,end; std::string text; };
inline std::vector<Chunk> plan(const std::vector<unsigned>&files) {
    std::vector<Chunk> r; uint64_t base=0;
    for(unsigned i=0;i<files.size();++i){
        if(!files[i] || base+files[i]>UINT32_MAX)return {};
        for(unsigned start=0;;) {
            unsigned end=unsigned(std::min<uint64_t>(uint64_t(start)+chunk_ms,files[i]));
            r.push_back({i,start,end,unsigned(base)});
            if(end==files[i])break;
            start=end-overlap_ms;
        }
        base+=files[i];
    }
    return r;
}
inline uint32_t le(const unsigned char *p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
inline bool wav(const std::string &path,std::vector<float>&out) {
    std::ifstream f(path,std::ios::binary|std::ios::ate);
    auto n=f.tellg(); if(n<44 || n>int64_t(2)*16000*(chunk_ms/1000+1)+65536)return false;
    f.seekg(0);std::vector<unsigned char>b((size_t)n);
    if(!f.read((char*)b.data(),n)||memcmp(b.data(),"RIFF",4)||memcmp(b.data()+8,"WAVE",4)||le(b.data()+4)+uint64_t(8)!=b.size())return false;
    bool fmt=false;
    for(size_t p=12;p+8<=b.size();){
        unsigned len=le(&b[p+4]);size_t d=p+8;
        if(len>b.size()-d)return false;
        if(!memcmp(&b[p],"fmt ",4)){
            if(len<16||b[d]!=1||b[d+1]||b[d+2]!=1||b[d+3]||le(&b[d+4])!=16000||le(&b[d+8])!=32000||b[d+12]!=2||b[d+13]||b[d+14]!=16||b[d+15])return false;
            fmt=true;
        }else if(!memcmp(&b[p],"data",4)){
            if(!fmt||len%2||!len)return false;
            out.resize(len/2);
            for(size_t i=0;i<out.size();++i){unsigned x=b[d+i*2]|unsigned(b[d+i*2+1])<<8;out[i]=float((x<32768?int(x):int(x)-65536))/32768.f;}
            return true;
        }
        p=d+len+(len&1);
    }
    return false;
}
// Conservative stationary-audio gate. Learned VAD is still required for real jobs.
// A steady tone, stationary noise, and silence are not speech evidence.
inline bool energy_speech(const std::vector<float>&s){
    constexpr size_t frame=320, block=25;
    for(size_t k=0;k+frame*block<=s.size();k+=frame*block){
        double lo=1,hi=0,avg=0;
        for(size_t j=0;j<block;++j){double e=0;for(size_t i=0;i<frame;++i){double x=s[k+j*frame+i];e+=x*x;}e=std::sqrt(e/frame);lo=std::min(lo,e);hi=std::max(hi,e);avg+=e;}
        if(hi>.008 && avg/block>.002 && hi>3*lo+.006)return true;
    }
    return false;
}
inline std::vector<std::string> words(const std::string&s){
    std::vector<std::string> r;std::string t;
    const auto *p=(const unsigned char*)s.data(),*end=p+s.size();
    while(p<end){const auto *start=p;unsigned c=st_suggest_cp(&p,end);
        if(c!=0xfffd&&st_suggest_wordchar(c)&&!(c>=0x2190&&c<=0x2bff)&&!(c>=0x1f000&&c<=0x1faff)){
            if(c>='A'&&c<='Z')t+=char(c+32);else t.append((const char*)start,(size_t)(p-start));
        }else if(!t.empty()){r.push_back(t);t.clear();}
    }
    if(!t.empty())r.push_back(t);return r;
}
inline std::string normalized(const std::string&s){std::string r;for(auto&w:words(s)){if(!r.empty())r+=' ';r+=w;}return r;}
inline bool loop(const std::vector<std::string>&w){
    // Ordinary emphatic dialogue may repeat a short unit three times. Reject
    // only a dominant repeated run, with stronger evidence for shorter units.
    for(size_t i=0;i<w.size();++i)for(size_t n=1;n<=12&&i+3*n<=w.size();++n){
        size_t repeats=1;
        while(i+(repeats+1)*n<=w.size()&&
              std::equal(w.begin()+i,w.begin()+i+n,w.begin()+i+repeats*n))++repeats;
        size_t covered=repeats*n,minimum=n==1?5:n==2?4:3;
        // A whole segment consisting of three identical two-word phrases is
        // still a loop (the existing "trees leaves" regression).
        bool entire_pair_loop=n==2&&repeats==3&&covered==w.size();
        if((repeats>=minimum||entire_pair_loop)&&covered*5>=w.size()*3)return true;
    }
    return false;
}
inline bool filler(const std::string&s){
    static const char *exact[]={"thank you for watching","thanks for watching","please subscribe","subscribe to my channel"};
    for(auto t:exact)if(s==t)return true;
    return s=="subtitles by"||s.rfind("subtitles by ",0)==0;
}
inline bool sound_only(const std::string &s){
    auto a=s.find_first_not_of(" \t\r\n"),b=s.find_last_not_of(" \t\r\n");
    if(a==std::string::npos)return true;
    if((s[a]=='['&&s[b]==']')||(s[a]=='('&&s[b]==')')){
        auto t=normalized(s);static const char* tags[]={"music","applause","silence","noise","instrumental","background music","sound effect","laughter","inaudible"};
        for(auto tag:tags)if(t==tag)return true;
    }
    auto t=s;for(auto mark:{"♪","♫","♬"})for(size_t p;(p=t.find(mark))!=std::string::npos;)t.erase(p,strlen(mark));
    return words(t).empty();
}
inline bool valid_text(const std::string&s){
    for(size_t i=0;i<s.size();){auto c=(unsigned char)s[i];if(c<32&&c!=' '&&c!='\t'&&c!='\n'&&c!='\r')return false;
        unsigned n=st_tr_utf8((const unsigned char*)s.data()+i,s.size()-i);if(!n)return false;i+=n;}
    return !s.empty()&&s.size()<=ST_TRANSCRIPT_TEXT;
}
inline unsigned filter(std::vector<Speech>&s){
    std::vector<bool> bad(s.size());std::vector<std::string> norm(s.size());unsigned dropped=0;
    for(size_t i=0;i<s.size();++i){
        auto &x=s[i];auto w=words(x.text);norm[i]=normalized(x.text);
        uint64_t ms=x.end>x.start?x.end-x.start:0;
        bad[i]=!ms||!valid_text(x.text)||sound_only(x.text)||loop(w)||uint64_t(w.size())*1000>8*ms+2000||(ms>=6000&&uint64_t(w.size())*4000<ms);
    }
    // Check neighbouring actual speech, not punctuation or rejected sound tags.
    for(size_t i=0;i<s.size();++i)if(!bad[i]&&filler(norm[i])){
        bool neighboring_speech=false;
        for(size_t j=i;j>0;){--j;if(uint64_t(s[j].end)+2000<s[i].start)break;if(!bad[j]&&!filler(norm[j])){neighboring_speech=true;break;}}
        for(size_t j=i+1;!neighboring_speech&&j<s.size()&&uint64_t(s[i].end)+2000>=s[j].start;++j)if(!bad[j]&&!filler(norm[j]))neighboring_speech=true;
        if(!neighboring_speech)bad[i]=true;
    }
    for(size_t i=0;i<s.size();){size_t j=i+1;while(j<s.size()&&!norm[i].empty()&&norm[j]==norm[i]&&uint64_t(s[j-1].end)+3000>=s[j].start)++j;if(j-i>=3)for(size_t k=i;k<j;k++)bad[k]=true;i=j;}
    size_t n=0;for(size_t i=0;i<s.size();++i){if(bad[i])++dropped;else {if(n!=i)s[n]=std::move(s[i]);++n;}}s.resize(n);return dropped;
}
inline std::string encode(const std::vector<Speech>&s){
    std::string r;for(auto &x:s){r+=std::to_string(x.start)+'\t'+std::to_string(x.end)+'\t';
        for(char c:x.text)r+=c=='\t'||c=='\r'||c=='\n'?' ':c;r+='\n';}return r;
}
inline bool decode(const std::string&s,unsigned duration,std::vector<Speech>&out){
    if(s.empty())return true;
    auto t=story_transcript_parse((const unsigned char*)s.data(),s.size(),ST_TR_TSV,duration,nullptr,nullptr);
    bool ok=!t.error&&!t.skipped_invalid&&!t.dropped_past_end&&!t.truncated;
    if(ok)for(size_t i=0;i<t.count;++i){auto &x=t.segments[i];if(x.end_ms>duration){ok=false;break;}out.push_back({x.start_ms,x.end_ms,x.text});}
    story_transcript_free(&t);return ok;
}
// Assign ownership by overlap midpoint; this chooses the chunk farthest from its edge.
inline void merge(std::vector<Speech>&out,const std::vector<Speech>&s,const std::vector<Chunk>&p,size_t i){
    auto c=p[i];unsigned low=c.start,high=c.end;
    if(i&&p[i-1].file==c.file)low+=overlap_ms/2;
    if(i+1<p.size()&&p[i+1].file==c.file)high-=overlap_ms/2;
    for(auto x:s){
        if(x.end>c.end-c.start||x.start>=x.end)continue;
        unsigned mid=c.start+x.start+(x.end-x.start)/2;
        if(mid<low||mid>=high)continue;
        x.start+=c.offset+c.start;x.end+=c.offset+c.start;
        if(!out.empty()&&x.start<out.back().end&&normalized(x.text)==normalized(out.back().text))continue;
        out.push_back(std::move(x));
    }
}
// Cache signatures intentionally exclude CPU threads and episode size. Keep
// the v2 spelling so already analysed M3 books can be resumed unchanged.
inline std::string signature(const std::string&model,const std::string&vad,unsigned language){
    return "hearing-v2/"+model+"/"+vad+"/"+std::to_string(language);
}
inline std::vector<Chunk> cached_plan(const std::string&sig,unsigned duration){
    if(sig.rfind("hearing-v2/",0)!=0)return {};
    size_t pos=0;
    for(int i=0;i<4;i++){pos=sig.find('/',pos);if(pos==std::string::npos)return {};++pos;}
    std::vector<unsigned> files;uint64_t total=0;
    while(pos<sig.size()){
        size_t end=sig.find('/',pos);if(end==std::string::npos)end=sig.size();
        size_t colon=sig.find(':',pos);
        if(colon==std::string::npos||colon>=end||colon==pos||colon+1==end||files.size()>=64)return {};
        uint64_t n=0;
        for(size_t i=colon+1;i<end;i++){if(sig[i]<'0'||sig[i]>'9')return {};n=n*10+(sig[i]-'0');if(n>UINT32_MAX)return {};}
        if(!n||total+n>duration)return {};
        files.push_back((unsigned)n);total+=n;pos=end+1;
    }
    return total==duration?plan(files):std::vector<Chunk>{};
}
inline unsigned episode_end(unsigned done,unsigned total,unsigned next){
    return !next||next>=total-done?total:done+next;
}
constexpr unsigned preview_margin_ms=180000;
struct Prefix {
    std::vector<Speech> speech;
    size_t bytes=0;
    unsigned done=0,dropped=0;
    bool append(const std::vector<Chunk>&p,const std::string&body,unsigned drops){
        if(done>=p.size()||body.size()>ST_TRANSCRIPT_BYTES-bytes)return false;
        const auto c=p[done];std::vector<Speech> part;
        if(!decode(body,c.end-c.start,part))return false;
        // Whisper windows are capped at 28 seconds; keep the lookahead bound.
        for(const auto&x:part)if(x.end-x.start>28000)return false;
        merge(speech,part,p,done);
        if(speech.size()>ST_TRANSCRIPT_SEGMENTS)return false;
        bytes+=body.size();dropped+=drops;++done;return true;
    }
};
struct Preview {
    std::vector<StoryProposal> proposals;
    unsigned done=0,total=0,analysed=0,ready=0,waiting=0,segments=0,dropped=0;
    unsigned brain_pending=0;bool brain_on=false;
};
// The two agreeing M1 windows can look 75 seconds past a cue. The worker's
// speech segments are at most 28s; a cross-edge three-segment repetition
// can retract at most two such segments (+3s gaps and 3s overlap).
// 180s covers both lookaheads. A partial book never confirms the edge.
// Refilter a COPY so that resume and full-run filtering see identical input.
inline bool preview(const Prefix&prefix,const std::vector<Chunk>&p,unsigned duration,
                    Preview&out,StoryCancel cancel=nullptr,void*arg=nullptr){
    out={};out.done=prefix.done;out.total=(unsigned)p.size();out.dropped=prefix.dropped;
    if(!prefix.done)return true;
    if(prefix.done>p.size())return false;
    const auto c=p[prefix.done-1];out.analysed=c.offset+c.end;
    bool complete=prefix.done==p.size();
    out.ready=complete?duration:out.analysed>preview_margin_ms?out.analysed-preview_margin_ms:0;
    auto speech=prefix.speech;
    std::stable_sort(speech.begin(),speech.end(),[](auto&a,auto&b){return a.start<b.start;});
    out.dropped+=filter(speech);out.segments=(unsigned)speech.size();
    std::vector<StorySegment> segments;
    for(auto&x:speech)if(x.start<out.analysed)segments.push_back({x.start,x.end,x.text.c_str()});
    out.proposals.resize(out.analysed/story_suggest_defaults().min_scene_ms+1);
    // Hand cues/discards are applied in the editor, not in the classifier:
    // accepting one episode cannot change the later inference.
    int n=story_suggest_cancel(segments.data(),segments.size(),out.analysed,nullptr,0,nullptr,
        out.proposals.data(),out.proposals.size(),cancel,arg);
    if(n<0)return false;out.proposals.resize(n);
    if(!complete){
        auto it=std::remove_if(out.proposals.begin(),out.proposals.end(),[&](const StoryProposal&x){
            return !out.ready||x.ms>out.ready;});
        out.waiting=(unsigned)(out.proposals.end()-it);out.proposals.erase(it,out.proposals.end());
    }
    return true;
}

}
