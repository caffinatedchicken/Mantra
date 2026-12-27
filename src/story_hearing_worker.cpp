// SPDX-License-Identifier: GPL-3.0-or-later
// No networking, no stdout/stderr transcription, only fixed sandbox filenames.
#include "story_hearing_core.h"
#include "whisper.h"
#include <memory>
#include <cstdlib>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

static void quiet(ggml_log_level,const char*,void*){}
static bool magic(const char*path){
    std::ifstream f(path,std::ios::binary);unsigned char b[4];return bool(f.read((char*)b,4))&&hearing::le(b)==0x67676d6c;
}
int main(int argc,char**argv){
#ifdef _WIN32
    SetErrorMode(SEM_NOGPFAULTERRORBOX|SEM_FAILCRITICALERRORS);
#endif
    whisper_log_set(quiet,nullptr);ggml_log_set(quiet,nullptr);
    try {
        if(argc!=4||(strcmp(argv[1],"validate")&&strcmp(argv[1],"transcribe")))return 5;
        int language=atoi(argv[2]),threads=atoi(argv[3]);
        if(language<0||language>2||threads<1||threads>128)return 5;
        if(!magic("model.bin"))return 2;
        if(!magic("vad.bin"))return 3;
        auto cp=whisper_context_default_params();cp.use_gpu=false;
        std::unique_ptr<whisper_context,decltype(&whisper_free)> ctx(whisper_init_from_file_with_params("model.bin",cp),whisper_free);
        if(!ctx)return 2;
        bool multilingual=whisper_is_multilingual(ctx.get());
        if(!multilingual&&language==2)return 4;
        auto vp=whisper_vad_default_context_params();vp.use_gpu=false;vp.n_threads=threads;
        std::unique_ptr<whisper_vad_context,decltype(&whisper_vad_free)> vad(whisper_vad_init_from_file_with_params("vad.bin",vp),whisper_vad_free);
        if(!vad)return 3;
        if(!strcmp(argv[1],"validate"))return 0;
        std::vector<float> audio;if(!hearing::wav("speech.wav",audio))return 5;
        std::vector<hearing::Speech> result;unsigned dropped=0;
        if(hearing::energy_speech(audio)){
            auto v=whisper_vad_default_params();v.max_speech_duration_s=28.0f;v.min_silence_duration_ms=500;
            std::unique_ptr<whisper_vad_segments,decltype(&whisper_vad_free_segments)> regions(
                whisper_vad_segments_from_samples(vad.get(),v,audio.data(),(int)audio.size()),whisper_vad_free_segments);
            if(!regions)return 5;
            auto p=whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
            p.n_threads=threads;p.no_context=true;p.suppress_nst=true;
            p.print_progress=p.print_realtime=p.print_special=p.print_timestamps=false;
            p.language=language==2?"da":(language==1||!multilingual)?"en":"auto";
            p.detect_language=false;
            std::vector<hearing::AudioRange> speech;
            for(int i=0;i<whisper_vad_segments_n_segments(regions.get());++i){
                auto a=whisper_vad_segments_get_segment_t0(regions.get(),i),b=whisper_vad_segments_get_segment_t1(regions.get(),i);
                if(!std::isfinite(a)||!std::isfinite(b)||a<0||b<=a)continue;
                size_t start=(size_t)std::min<double>(audio.size(),a*160.0),end=(size_t)std::min<double>(audio.size(),b*160.0);
                if(end>start)speech.push_back({start,end});
            }
            // Group short VAD regions in the original audio, not a compressed
            // speech-only buffer: Whisper's local centisecond times still map
            // to the same chunk by adding this exact window's sample offset.
            for(auto window:hearing::speech_windows(std::move(speech),audio.size())){
                size_t start=window.start,end=window.end;
                if(whisper_full(ctx.get(),p,audio.data()+start,(int)(end-start)))return 5;
                for(int j=0;j<whisper_full_n_segments(ctx.get());++j){
                    if(whisper_full_get_segment_no_speech_prob(ctx.get(),j)>p.no_speech_thold){++dropped;continue;}
                    int64_t x=whisper_full_get_segment_t0(ctx.get(),j),y=whisper_full_get_segment_t1(ctx.get(),j);
                    if(x<0||y<=x||x>60000||y>60000){++dropped;continue;}
                    unsigned ms1=(unsigned)std::min<uint64_t>(end/16,start/16+uint64_t(x)*10);
                    unsigned ms2=(unsigned)std::min<uint64_t>(end/16,start/16+uint64_t(y)*10);
                    const char *txt=whisper_full_get_segment_text(ctx.get(),j);
                    if(!txt||ms2<=ms1){++dropped;continue;}
                    std::string t(txt);if(t.size()>ST_TRANSCRIPT_TEXT){++dropped;continue;}
                    result.push_back({ms1,ms2,std::move(t)});
                    if(result.size()>ST_TRANSCRIPT_SEGMENTS)return 5;
                }
            }
        }
        std::stable_sort(result.begin(),result.end(),[](auto&a,auto&b){return a.start<b.start;});
        dropped+=hearing::filter(result);
        auto body=hearing::encode(result);
        if(body.size()>ST_TRANSCRIPT_BYTES)return 5;
        std::ofstream out("result.tsv",std::ios::binary),counts("result.count",std::ios::binary);
        out<<body;counts<<dropped;out.close();counts.close();return out&&counts?0:5;
    }catch(...){return 5;}
}
