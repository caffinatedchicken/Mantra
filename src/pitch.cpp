/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "pitch.h"
#include "../third_party/stretch/signalsmith-stretch.h"
#include <cstring>
#include <cmath>

struct PitchStream {
    signalsmith::stretch::SignalsmithStretch<float> engine{42};
    unsigned channels, frames, valid, delay, slots, head=0, buffered=0;
    int previous=440;
    bool eof=false;
    std::vector<int32_t> raw;
    std::vector<unsigned> counts;
    std::vector<PitchPosition> positions;
    std::vector<std::vector<float>> input, output;

    PitchStream(unsigned rate,unsigned ch,unsigned block,unsigned bits):
            channels(ch),frames(block),valid(bits) {
        engine.presetDefault(ch,rate);
        delay=engine.inputLatency()+engine.outputLatency();
        slots=2+(delay+frames-1)/frames;
        raw.resize(size_t(slots)*frames*ch);
        counts.resize(slots);
        positions.resize(slots);
        input.assign(ch,std::vector<float>(frames));
        output=input;
    }
    int32_t *block(unsigned slot){return raw.data()+size_t(slot)*frames*channels;}
    void process(unsigned offset,unsigned length){
        for(unsigned i=0;i<length;i++){
            unsigned pos=offset+i;
            int32_t *sample=block((head+pos/frames)%slots)+(pos%frames)*channels;
            for(unsigned c=0;c<channels;c++)input[c][i]=float(sample[c]/2147483648.0);
        }
        engine.process(input,length,output,length);
    }
    int read(int hz,PitchRead reader,void *ctx,int32_t *dst,PitchPosition *meta){
        while(buffered<slots){
            unsigned slot=(head+buffered)%slots;
            int32_t *data=block(slot);
            unsigned count=eof?0:reader(ctx,data,&positions[slot]);
            if(count<frames)eof=true;
            counts[slot]=count;
            std::fill(data+count*channels,data+frames*channels,0);
            ++buffered;
        }
        unsigned count=counts[head];
        *meta=positions[head];
        if(!count)return 0;
        if(hz==440){
            std::memcpy(dst,block(head),sizeof(*dst)*count*channels);
        }else{
            if(previous!=hz)engine.setTransposeFactor(hz/440.0f);
            if(previous==440){
                engine.reset();
                for(unsigned i=0;i<delay;i+=frames)process(i,std::min(frames,delay-i));
            }
            process(delay,count);
            for(unsigned i=0;i<count;i++)for(unsigned c=0;c<channels;c++){
                double v=std::max(-2147483648.0,std::min(2147483647.0,output[c][i]*2147483648.0));
                dst[i*channels+c]=int32_t(uint32_t(std::llround(v)) & (UINT32_MAX<<(32-valid)));
            }
        }
        previous=hz;
        head=(head+1)%slots;
        --buffered;
        return int(count);
    }
};
PitchStream *pitch_open(unsigned rate,unsigned channels,unsigned frames,unsigned valid){
    try{return new PitchStream(rate,channels,frames,valid);}catch(...){return nullptr;}
}
int pitch_read(PitchStream *s,int hz,PitchRead r,void *ctx,int32_t *dst,PitchPosition *meta){
    try{return s->read(hz,r,ctx,dst,meta);}catch(...){return -1;}
}
void pitch_close(PitchStream *s){delete s;}
