/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/equalizer.h"
#include "../src/eq_presets.h"
int main(void){
    EqStage stage;EqSettings s={0};
    for(unsigned width=2;width<=4;width++){
        uint8_t input[1024],copy[1024];
        for(unsigned i=0;i<sizeof(input);i++)input[i]=(uint8_t)(37*i);
        s.band[0]=12;s.preamp=12;
        memcpy(copy,input,sizeof(input));eq_configure(&stage,&s,48000);
        eq_process(&stage,copy,100,2,width,width*8);
        assert(!memcmp(copy,input,sizeof(input)));
    }
    for(int band=0;band<EQ_BANDS;band++){
        s=(EqSettings){.enabled=1};s.band[band]=6;
        eq_configure(&stage,&s,48000);
        double input=0,output=0;
        for(int i=0;i<48000;i++){
            int16_t pcm[2]={(int16_t)(3000*sin(6.28318530718*eq_hz[band]*i/48000)),0};
            int original=pcm[0];eq_process(&stage,(uint8_t*)pcm,1,2,2,16);
            assert(pcm[1]==0);
            if(i>24000){input+=(double)original*original;output+=(double)pcm[0]*pcm[0];}
        }
        assert(fabs(10*log10(output/input)-6)<0.02);
    }
    s=(EqSettings){.enabled=1,.preamp=12};eq_configure(&stage,&s,44100);
    for(int i=0;i<1000;i++){
        int32_t pcm[2]={INT32_MAX,INT32_MIN/2};
        eq_process(&stage,(uint8_t*)pcm,1,2,4,32);
        assert(pcm[0]>=INT32_MAX-1 && pcm[1]<=-1073741822);
    }
    for(unsigned p=0;p<sizeof(factory_eq)/sizeof(*factory_eq);p++){
        s=factory_eq[p].curve;
        assert(eq_valid(&s));
        for(unsigned rate=24000;rate<=192000;rate*=2){
            eq_configure(&stage,&s,rate);
            for(double hz=20;hz<rate*0.5;hz*=1.025)
                assert(eq_response_db(&stage,hz,rate)<0.001);
        }
    }
    EqStage dry={0};
    s=(EqSettings){.enabled=1,.preamp=-12};
    eq_configure(&stage,&s,48000);
    unsigned remaining=480;
    int last=10000;
    for(int i=0;i<480;i++){
        int16_t pcm=10000;
        eq_render(&stage,&dry,&remaining,480,(uint8_t*)&pcm,1,1,2,16);
        assert(pcm<=last && last-pcm<=17);last=pcm;
    }
    assert(!remaining && abs(last-2512)<=1);
    puts("PASS bypass, ten band responses, stereo independence and linked headroom");
}
