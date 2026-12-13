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
/* Small-signal transfer magnitude of the configured cascade, before limiting. */
static double eq_response_db(const EqStage *stage,double frequency,unsigned rate){
    double w=6.283185307179586*frequency/rate;
    double c=cos(w),s=sin(w),cc=cos(2*w),ss=sin(2*w);
    double db=stage->settings.preamp;
    for(unsigned i=0;i<stage->count;i++){
        const EqBand *b=&stage->active[i];
        double nr=b->b0+b->b1*c+b->b2*cc, ni=b->b1*s+b->b2*ss;
        double dr=1+b->a1*c+b->a2*cc, di=b->a1*s+b->a2*ss;
        db+=10*log10((nr*nr+ni*ni)/(dr*dr+di*di));
    }
    return db;
}

static int eq_processing(const EqStage *eq){
    return eq->settings.enabled && (eq->settings.preamp || eq->count);
}
static void eq_frame(EqStage *eq,const double input[2],double out[2],unsigned channels,double ceiling){
    double peak=0;
    for(unsigned c=0;c<channels;c++){
        double x=input[c]*eq->gain;
        for(unsigned i=0;i<eq->count;i++){
            EqBand *b=&eq->active[i];
            double y=b->b0*x+b->z1[c];
            b->z1[c]=b->b1*x-b->a1*y+b->z2[c];
            b->z2[c]=b->b2*x-b->a2*y;
            x=y;
        }
        out[c]=x;peak=fmax(peak,fabs(x));
    }
    eq->limiter+=eq->recovery*(1-eq->limiter);
    if(peak*eq->limiter>ceiling)eq->limiter=ceiling/peak;
    for(unsigned c=0;c<channels;c++)out[c]*=eq->limiter;
}

/* Blend two independently running filter histories during live edits. */
static void eq_render(EqStage *eq,EqStage *previous,unsigned *remaining,unsigned length,
                      uint8_t *pcm,unsigned frames,unsigned channels,unsigned width,unsigned bits){
    unsigned pad=8*width-bits;
    double scale=ldexp(1.0,bits-1),ceiling=1-1/scale;
    int wet=eq_processing(eq),was_wet=previous && eq_processing(previous);
    for(unsigned frame=0;frame<frames;frame++,pcm+=channels*width){
        if(!wet && !*remaining)return;
        double input[2]={0},out[2],old[2];
        for(unsigned c=0;c<channels;c++){
            uint32_t raw=0;
            for(unsigned k=0;k<width;k++)raw|=(uint32_t)pcm[c*width+k]<<(8*k);
            int64_t sample=raw>>pad;
            if(sample>=(int64_t)scale)sample-=2*(int64_t)scale;
            input[c]=sample/scale;
        }
        if(wet)eq_frame(eq,input,out,channels,ceiling);
        else memcpy(out,input,sizeof(out));
        if(*remaining){
            if(was_wet)eq_frame(previous,input,old,channels,ceiling);
            else memcpy(old,input,sizeof(old));
            double mix=(double)(--*remaining)/length;
            for(unsigned c=0;c<channels;c++)out[c]+=(old[c]-out[c])*mix;
        }
        for(unsigned c=0;c<channels;c++){
            uint32_t raw=(uint32_t)llround(out[c]*scale)<<pad;
            for(unsigned k=0;k<width;k++)pcm[c*width+k]=(uint8_t)(raw>>(8*k));
        }
    }
}
static void eq_process(EqStage *eq,uint8_t *pcm,unsigned frames,unsigned channels,unsigned width,unsigned bits){
    unsigned remaining=0;
    eq_render(eq,NULL,&remaining,0,pcm,frames,channels,width,bits);
}
