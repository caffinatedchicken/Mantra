// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "equalizer.h"
typedef struct {int warmth,clarity,treble;} VoiceTone;
static const VoiceTone voice_presets[]={{0,0,0},{-3,3,0},{3,1,-1},{-2,2,-4}};
static EqSettings voice_curve(VoiceTone tone){
    EqSettings s={0};
    if(!tone.warmth && !tone.clarity && !tone.treble)return s;
    s.enabled=1;
    s.band[0]=-5;s.band[1]=-4;
    s.band[2]=tone.warmth/2;s.band[3]=tone.warmth;s.band[4]=tone.warmth/2;
    s.band[6]=s.band[7]=tone.clarity;
    s.band[8]=s.band[9]=tone.treble;
    int peak=0;
    for(int i=0;i<EQ_BANDS;i++)if(s.band[i]>peak)peak=s.band[i];
    s.preamp=peak?-peak-2:0;
    return s;
}
static unsigned book_target(int seconds,unsigned duration){
    return !duration || seconds<=0?0:(unsigned)seconds>=duration?duration-1:(unsigned)seconds;
}
