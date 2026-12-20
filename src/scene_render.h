/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "soundscape_dsp.h"

enum { SC_MAX_MINUTES=180, SC_BYTES=6 };
static int sc_export_valid(int minutes,int in,int out){
    return minutes>=1 && minutes<=SC_MAX_MINUTES && in>=0 && out>=0 &&
           in<=minutes*60 && out<=minutes*60-in;
}
// Keep the waveform clock, filters, event generators and clip cursor intact.
// A stopped scene starts a fresh timeline scaled to the requested duration.
static void sc_prepare_export(ScSynth *s,const SceneMix *mix,int live,uint64_t frames){
    s->exportFrames=frames;
    s->holdLevels=live;
    if(live)sc_targets(mix,s->elapsed,s->target);
    else if(mix->program)s->nextStorm=(double)frames/SC_RATE*(20.0/45);
    s->elapsed=0;
}
static void sc_pcm24(ScSynth *s,const SceneMix *mix,uint64_t fadeIn,uint64_t fadeOut,
                     float *samples,unsigned char *bytes,unsigned frames){
    uint64_t pos=s->elapsed;
    sc_render(s,mix,samples,frames);
    for(unsigned n=0;n<frames;n++,pos++){
        uint64_t left=s->exportFrames-1-pos;
        double gain=pos<fadeIn?sc_rise((double)pos,0,(double)fadeIn):
                    left<fadeOut?sc_rise((double)left,0,(double)fadeOut):1;
        for(int k=0;k<2;k++){
            // sc_render bounds both channels below 0.91 full scale.
            uint32_t sample=(uint32_t)(int32_t)lround(*samples++*gain*8388608.0);
            *bytes++=(unsigned char)sample;
            *bytes++=(unsigned char)(sample>>8);
            *bytes++=(unsigned char)(sample>>16);
        }
    }
}
