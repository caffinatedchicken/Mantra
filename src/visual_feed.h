/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
typedef struct {uint8_t stereo[2048]; unsigned head,phase,rate;} VisualFeed;
static void feed_pcm(VisualFeed *f,const uint8_t *pcm,unsigned frames,unsigned channels,unsigned bytes,unsigned rate){
    if(!rate || !channels || bytes<2 || bytes>4)return;
    if(rate!=f->rate){f->phase=0;f->rate=rate;}
    for(unsigned i=0;i<frames;i++,pcm+=channels*bytes){
        f->phase+=rate<44100?rate:44100;
        if(f->phase<rate)continue;
        f->phase-=rate;
        f->stereo[2*f->head]=pcm[bytes-1]^128;
        f->stereo[2*f->head+1]=pcm[(channels>1?2:1)*bytes-1]^128;
        f->head=(f->head+1)%1024;
    }
}
