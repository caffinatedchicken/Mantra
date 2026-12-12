/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

enum { EQ_BANDS=10 };
static const double eq_hz[EQ_BANDS]={31.25,62.5,125,250,500,1000,2000,4000,8000,16000};
typedef struct { int enabled,preamp,band[EQ_BANDS]; } EqSettings;
typedef struct { double b0,b1,b2,a1,a2,z1[2],z2[2]; } EqBand;
typedef struct {
    EqBand active[EQ_BANDS];
    unsigned count;
    double gain,limiter,recovery;
    EqSettings settings;
} EqStage;

static int eq_valid(const EqSettings *s){
    if((s->enabled!=0 && s->enabled!=1) || s->preamp< -12 || s->preamp>12)return 0;
    for(int i=0;i<EQ_BANDS;i++)if(s->band[i]<-12 || s->band[i]>12)return 0;
    return 1;
}
static void eq_configure(EqStage *eq,const EqSettings *s,unsigned rate){
    memset(eq,0,sizeof(*eq));eq->settings=*s;
    eq->gain=pow(10.0,s->preamp/20.0);
    eq->limiter=1;eq->recovery=-expm1(-1.0/(0.08*rate));
    for(int i=0;i<EQ_BANDS;i++){
        if(!s->band[i] || eq_hz[i]>=rate*0.5)continue;
        EqBand *b=&eq->active[eq->count++];
        double w=6.283185307179586*eq_hz[i]/rate;
        double a=pow(10.0,s->band[i]/40.0),alpha=sin(w)/(2*1.41421356237);
        double norm=1/(1+alpha/a);
        b->b0=(1+alpha*a)*norm;b->b1=b->a1=-2*cos(w)*norm;
        b->b2=(1-alpha*a)*norm;b->a2=(1-alpha/a)*norm;
    }
}
/* Process only the valid PCM bits. Link peak attenuation across channels to
   preserve the stereo image and release it smoothly after an overload. */
static void eq_process(EqStage *eq,uint8_t *pcm,unsigned frames,unsigned channels,unsigned width,unsigned bits){
    if(!eq->settings.enabled || (!eq->count && !eq->settings.preamp))return;
    unsigned pad=8*width-bits;
    double scale=ldexp(1.0,bits-1),ceiling=1-1/scale;
    for(unsigned frame=0;frame<frames;frame++,pcm+=channels*width){
        double y[2],peak=0;
        for(unsigned c=0;c<channels;c++){
            uint32_t raw=0;
            for(unsigned k=0;k<width;k++)raw|=(uint32_t)pcm[c*width+k]<<(8*k);
            int64_t sample=raw>>pad;
            if(sample>=(int64_t)scale)sample-=2*(int64_t)scale;
            double x=sample/scale*eq->gain;
            for(unsigned i=0;i<eq->count;i++){
                EqBand *b=&eq->active[i];
                double out=b->b0*x+b->z1[c];
                b->z1[c]=b->b1*x-b->a1*out+b->z2[c];
                b->z2[c]=b->b2*x-b->a2*out;
                x=out;
            }
            y[c]=x;peak=fmax(peak,fabs(x));
        }
        eq->limiter+=eq->recovery*(1-eq->limiter);
        if(peak*eq->limiter>ceiling)eq->limiter=ceiling/peak;
        for(unsigned c=0;c<channels;c++){
            uint32_t raw=(uint32_t)llround(y[c]*eq->limiter*scale)<<pad;
            for(unsigned k=0;k<width;k++)pcm[c*width+k]=(uint8_t)(raw>>(8*k));
        }
    }
}
