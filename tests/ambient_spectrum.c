// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/ambient_spectrum.h"
#include <assert.h>
#include <string.h>

static void check_tone(unsigned bin,unsigned band,int opposite){
    uint8_t stereo[2*AMBIENT_FRAMES];
    for(unsigned i=0;i<AMBIENT_FRAMES;i++){
        int sample=(int)(100*sin(6.283185307179586*bin*i/AMBIENT_FRAMES));
        stereo[2*i]=128+sample;
        stereo[2*i+1]=128+(opposite?-sample:sample);
    }
    float levels[AMBIENT_BANDS];
    ambient_analyze(stereo,levels);
    assert(levels[band]>0.7f);
    for(unsigned i=0;i<AMBIENT_BANDS;i++)
        if(i+1<band || i>band+1)assert(levels[i]<0.1f);
}
int main(void){
    check_tone(4,3,0);
    check_tone(180,19,1);
    uint8_t silence[2*AMBIENT_FRAMES];
    memset(silence,128,sizeof(silence));
    float bars[AMBIENT_BANDS],target[AMBIENT_BANDS]={1};
    ambient_analyze(silence,bars);
    for(unsigned i=0;i<AMBIENT_BANDS;i++)assert(bars[i]==0);
    assert(ambient_step(bars,target) && bars[0]>0 && bars[0]<1);
    float previous=bars[0];
    assert(ambient_step(bars,NULL) && bars[0]>0 && bars[0]<previous);
    for(int i=0;i<40;i++)ambient_step(bars,NULL);
    assert(!ambient_step(bars,NULL) && bars[0]==0);
}
