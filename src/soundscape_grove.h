/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
// Time is measured in rendered stereo frames. The preview compresses only
// the automation curve, never the pitch, chirps or movement of individual sounds.
static double sc_rise(double t,double start,double end){
    double x=(t-start)/(end-start);
    if(x<=0)return 0;
    if(x>=1)return 1;
    return x*x*(3-2*x);
}
static void sc_targets(const SceneMix *mix,uint64_t elapsed,double *target){
    for(int i=0;i<SC_COUNT;i++)target[i]=mix->value[i];
    int duration=scene_seconds[mix->program];
    if(!duration)return;
    double m=45.0*elapsed/(duration*SC_RATE);
    target[SC_BIRDS]*=1-sc_rise(m,8,18);
    target[SC_WIND]*=1-.86*sc_rise(m,12,31);
    target[SC_RAIN]*=sc_rise(m,9,16)*(1-.65*sc_rise(m,27,35));
    target[SC_THUNDER]*=sc_rise(m,16,20)*(1-sc_rise(m,28,37));
    target[SC_SCRATCH]*=sc_rise(m,19,23);
    target[SC_GLASS]*=sc_rise(m,27,32);
    target[SC_NOISE]*=sc_rise(m,27,34);
    target[SC_MASTER]*=1-sc_rise(m,40,45);
}

// A separate random stream keeps the original mixes reproducible.
typedef struct {
    uint32_t seed;
    double nextBird,start,length,pan,phase,hz,sweep,volume;
    int chirps;
    double nextStroke,stroke,duration,side,friction,grain;
    double nextTap,tap,position,resonance,impact;
    double air[2],leaves[2];
} ScGrove;
static double grove_rand(ScGrove *g){
    g->seed=g->seed*1664525u+1013904223u;
    return (double)g->seed/4294967296.0;
}
static void sc_grove(ScGrove *g,double t,const double *p,double stereo[2]){
    double rate=.16+1.84*p[SC_ACTIVITY]/100;
    double bird=0,scratch=0,tap=0;
    if(t>=g->nextBird){
        if(!g->chirps){
            g->chirps=2+(int)(5*grove_rand(g));
            g->pan=.08+.84*grove_rand(g);
            g->hz=1730+1750*grove_rand(g);
            g->sweep=grove_rand(g)-.52;
            g->volume=.38+.62*grove_rand(g);
        }
        g->phase=0;g->start=t;
        g->length=.065+.104*grove_rand(g);
        g->nextBird=t+g->length+.045+.08*grove_rand(g);
        if(!--g->chirps)g->nextBird+=(1.2+6*grove_rand(g))/rate;
    }
    if(t<g->start+g->length && g->length>0){
        double x=(t-g->start)/g->length;
        double hz=g->hz*(1+g->sweep*x+.021*sin(24*x)+.035*g->chirps);
        g->phase+=sc_tau*hz/SC_RATE;
        double e=sin(.5*sc_tau*x);
        bird=e*e*g->volume*(sin(g->phase)+.16*sin(2*g->phase));
    }
    // A soft pass through hair: textured friction, tiny irregular catches,
    // a slow sweep across the ears and a pause before the next stroke.
    if(t>=g->nextStroke){
        g->stroke=t;g->duration=.44+.87*grove_rand(g);
        g->nextStroke=t+g->duration+(.12+1.2*grove_rand(g))/rate;
        g->side=grove_rand(g)>.5?1:-1;
    }
    double x=(t-g->stroke)/g->duration;
    if(x<1){
        if(grove_rand(g)<.004)g->grain=.4+grove_rand(g);
        g->grain*=.994;
        double rough=grove_rand(g)-grove_rand(g);
        g->friction+=.27*(rough-g->friction);
        double e=sin(.5*sc_tau*x);
        scratch=e*e*(.47+g->grain)*(g->friction+.16*rough);
    }
    if(t>=g->nextTap){
        g->tap=t;g->nextTap=t+.04-.063*log(1-grove_rand(g))/rate;
        g->impact=.34+.85*grove_rand(g);
        g->position=.1+.8*grove_rand(g);
        g->resonance=650+1200*grove_rand(g);
    }
    double age=t-g->tap;
    if(age<.04)tap=g->impact*exp(-170*age)*(1-sc_rise(age,.03,.04))*
        (sin(sc_tau*age*g->resonance)+.32*sin(sc_tau*age*2.7*g->resonance));
    for(int k=0;k<2;k++){
        double side=k?1:-1;
        double air=grove_rand(g)-grove_rand(g);
        g->air[k]+=.055*(air-g->air[k]);
        g->leaves[k]+=.011*(g->air[k]-g->leaves[k]);
        double gust=.74+.25*sin(.39*t+side*.37)+.15*sin(.87*t+side*.5);
        double wind=gust*(g->air[k]-g->leaves[k]);
        stereo[k]=wind*p[SC_WIND]/8+bird*p[SC_BIRDS]/60*(k?g->pan:1-g->pan)
                 +tap*p[SC_GLASS]/43*(k?g->position:1-g->position)
                 +scratch*p[SC_SCRATCH]/18*(1+side*g->side*.73*sin(2.6*x-1.3));
    }
}
