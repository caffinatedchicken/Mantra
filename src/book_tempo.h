// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "scene_clip.h"
#include "../third_party/stretch/signalsmith-stretch.h"
#include <cstdlib>
#include <cmath>
#include <memory>

// Worker-side only. Preserve the analysis state across prefetched blocks.
// Prime once per seek and flush the lookahead once at the end of the book.
class BookTempo {
    signalsmith::stretch::SignalsmithStretch<float> engine{42};
    unsigned tail=0;
public:
    bool process(SceneClip &clip,unsigned speed,bool first,bool last){
        if(speed==100)return true;
        if(!clip.frames || speed<75 || speed>200)return false;
        float rate=speed/100.f;
        unsigned skip=0;
        if(first){
            engine.presetDefault(2,CLIP_RATE);
            skip=engine.outputSeekLength(rate);
            tail=(skip*100+speed/2)/speed;
        }
        unsigned frames=(clip.frames*100+speed/2)/speed;
        unsigned padded=std::max(clip.frames,skip);
        unsigned body=(padded*100+speed/2)/speed-(first?tail:0);
        unsigned total=body+(last?tail:0);
        if(!total || (!last && clip.frames<skip))return false;
        std::vector<float> input[2],output[2];
        float *src[2],*dst[2];
        for(unsigned c=0;c<2;++c){
            input[c].resize(padded);output[c].resize(total);
            for(unsigned i=0;i<clip.frames;++i)input[c][i]=clip.pcm[2*i+c]/32768.f;
            src[c]=input[c].data()+skip;dst[c]=output[c].data();
        }
        if(first)engine.outputSeek(input,skip);
        if(body)engine.process(src,padded-skip,dst,body);
        if(last){
            for(auto &channel:dst)channel+=body;
            engine.flush(dst,tail,rate);
            if(first)total=frames;
        }
        auto pcm=static_cast<int16_t*>(std::malloc(total*4));
        if(!pcm)return false;
        for(unsigned i=0;i<total;++i)for(unsigned c=0;c<2;++c)
            pcm[2*i+c]=(int16_t)std::lround(std::clamp(output[c][i]*32768.f,-32768.f,32767.f));
        std::free(clip.pcm);clip={pcm,total};return true;
    }
};
