/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "../src/soundscape_dsp.h"

static ScSynth a,b;
static float samples[2*SC_RATE],copy[2*SC_RATE];
static double render_second(SceneMix *mix){
    double energy=0;
    sc_render(&a,mix,samples,SC_RATE);
    for(unsigned i=0;i<2*SC_RATE;i++){
        assert(isfinite(samples[i]) && fabs(samples[i])<=.901);
        energy+=samples[i]*samples[i];
    }
    return sqrt(energy/(2*SC_RATE));
}
static double tone(int channel,int hz){
    double x=0,y=0;
    for(int i=0;i<SC_RATE;i++){
        double t=sc_tau*i*hz/SC_RATE;
        x+=samples[2*i+channel]*cos(t);y+=samples[2*i+channel]*sin(t);
    }
    return 2*hypot(x,y)/SC_RATE;
}
int main(void){
    SceneMix mix=at_anchor;
    assert(scene_valid(&mix) && scene_valid(&stone_hall));
    sc_init(&a,&mix,591);sc_init(&b,&mix,591);
    double start=render_second(&mix);
    sc_render(&b,&mix,copy,1237);
    sc_render(&b,&mix,copy+2474,SC_RATE-1237);
    assert(!memcmp(samples,copy,sizeof(samples)) && samples[0]==0);
    for(int i=0;i<3;i++)render_second(&mix);
    assert(render_second(&mix)>start);
    mix.value[SC_OCEAN]=mix.value[SC_NOISE]=0;
    render_second(&mix);render_second(&mix);
    assert(tone(0,200)>.01 && tone(1,206)>.01 && tone(0,206)<1e-6 && tone(1,200)<1e-6);
    mix.value[SC_DELTA]=1000;
    float last=samples[2*SC_RATE-1];
    render_second(&mix);assert(fabs(samples[1]-last)<.001);
    render_second(&mix);assert(tone(1,210)>.01);
    mix.value[SC_MASTER]=0;
    render_second(&mix);assert(render_second(&mix)==0);
    for(int i=0;i<SC_COUNT;i++){
        mix.value[i]=scene_max(i)+1;assert(!scene_valid(&mix));
        mix.value[i]=scene_max(i);
    }
    mix.colour=3;assert(!scene_valid(&mix));
    for(int i=0;i<90;i++){
        mix.colour=i%3;assert(scene_valid(&mix));
        assert(render_second(&mix)>.02);
    }
    mix=stone_hall;
    sc_init(&a,&mix,42);
    for(int i=0;i<4;i++)render_second(&mix);
    assert(tone(0,240)>.001 && tone(1,360)>.001);
    puts("PASS Soundscapes stereo tones, presets, level bounds, ramps, mute, chunk continuity and long render");
}
