// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static void attenuate_pcm(uint8_t *pcm,size_t samples,unsigned width,unsigned bits,int percent){
    if(percent==100)return;
    if(!percent){memset(pcm,0,samples*width);return;}
    unsigned padding=width*8-bits;
    for(size_t i=0;i<samples;i++,pcm+=width){
        uint32_t raw=0;
        for(unsigned b=0;b<width;b++)raw|=(uint32_t)pcm[b]<<(8*b);
        int64_t value=raw>>padding;
        if(value>=((int64_t)1<<(bits-1)))value-=(int64_t)1<<bits;
        uint32_t scaled=(uint32_t)((value*percent)/100)<<padding;
        for(unsigned b=0;b<width;b++)pcm[b]=(uint8_t)(scaled>>(8*b));
    }
}
