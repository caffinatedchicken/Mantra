// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <math.h>
#include <stdint.h>

enum { AMBIENT_FRAMES=1024, AMBIENT_BANDS=24 };

// Pack left and right into one complex FFT. Summing mirrored bin powers
// preserves stereo energy even when the channels are in opposite phase.
static void ambient_analyze(const uint8_t *stereo, float *levels){
    static float window[AMBIENT_FRAMES], cosine[AMBIENT_FRAMES/2], sine[AMBIENT_FRAMES/2];
    static unsigned reverse[AMBIENT_FRAMES];
    static int initialized;
    if(!initialized){
        for(unsigned i=0;i<AMBIENT_FRAMES;i++){
            double angle=6.283185307179586*i/AMBIENT_FRAMES;
            window[i]=(float)((0.5-0.5*cos(angle))/128.0);
            if(i<AMBIENT_FRAMES/2){cosine[i]=(float)cos(angle);sine[i]=(float)-sin(angle);}
            reverse[i]=(reverse[i/2]>>1) | ((i&1)*(AMBIENT_FRAMES/2));
        }
        initialized=1;
    }
    float re[AMBIENT_FRAMES],im[AMBIENT_FRAMES];
    for(unsigned i=0;i<AMBIENT_FRAMES;i++){
        re[reverse[i]]=(stereo[2*i]-128)*window[i];
        im[reverse[i]]=(stereo[2*i+1]-128)*window[i];
    }
    for(unsigned half=1;half<AMBIENT_FRAMES;half*=2){
        unsigned stride=AMBIENT_FRAMES/(2*half);
        for(unsigned start=0;start<AMBIENT_FRAMES;start+=2*half){
            for(unsigned j=0;j<half;j++){
                unsigned a=start+j,b=a+half,k=j*stride;
                float x=re[b]*cosine[k]-im[b]*sine[k];
                float y=re[b]*sine[k]+im[b]*cosine[k];
                re[b]=re[a]-x;im[b]=im[a]-y;
                re[a]+=x;im[a]+=y;
            }
        }
    }
    static const unsigned edge[AMBIENT_BANDS+1]={1,2,3,4,5,6,8,10,13,16,20,25,32,40,50,63,80,100,126,159,200,252,318,400,512};
    for(unsigned band=0;band<AMBIENT_BANDS;band++){
        float peak=0;
        for(unsigned k=edge[band];k<edge[band+1];k++){
            unsigned mirror=AMBIENT_FRAMES-k;
            float power=re[k]*re[k]+im[k]*im[k]+re[mirror]*re[mirror]+im[mirror]*im[mirror];
            if(power>peak)peak=power;
        }
        levels[band]=fminf(1,sqrtf(sqrtf(peak)*2/AMBIENT_FRAMES));
    }
}

// Fixed-rate UI envelope; snap the tail to zero so idle rendering stops.
static int ambient_step(float *bars,const float *targets){
    int changed=0;
    for(unsigned i=0;i<AMBIENT_BANDS;i++){
        float target=targets?targets[i]:0;
        float value=bars[i]+(target-bars[i])*(target>bars[i]?0.55f:0.23f);
        if(fabsf(value-target)<0.002f)value=target;
        changed|=value!=bars[i];
        bars[i]=value;
    }
    return changed;
}
