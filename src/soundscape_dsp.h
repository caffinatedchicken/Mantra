/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "soundscape.h"
#include <math.h>
#include <string.h>

// Fixed stereo synthesis rate. All filter memories, timers and phases belong
// to the renderer. No sample files, callbacks, allocations or wall clock here.
enum { SC_RATE=48000,SC_STEP=240 };
static const double sc_tau=6.283185307179586;
#include "soundscape_grove.h"
#include "scene_abbey.h"
#include "scene_chant.h"
#include "scene_effects.h"
#include "world_dsp.h"
typedef struct {double a,b;} ScMemory;
typedef struct {double b0,b1,b2,a1,a2;} ScFilter;
typedef struct {ScMemory section[2];} ScBand;
// Two-pole Butterworth prototype transformed to each band at 48 kHz.
// First-section gains include RMS calibration for the indicated input.
static const ScFilter sc_filters[][2]={
    { // pink 27–13500 Hz
        {0.05356747237377, 0.1071349447475, 0.05356747237377, 0.2288607320494, 0.181540464502},
        {1, -2, 1, -1.995001772958, 0.9950142691646},
    },
    { // pink 37–185 Hz
        {2.833400215536e-05, 5.666800431071e-05, 2.833400215536e-05, -1.977970875027, 0.9784239553467},
        {1, -2, 1, -1.994400053047, 0.9944300029592},
    },
    { // pink 130–1240 Hz
        {0.001183561727462, 0.002367123454924, 0.001183561727462, -1.812782438505, 0.8330429500766},
        {1, -2, 1, -1.977106415044, 0.9774472455482},
    },
    { // white 580–3800 Hz
        {0.08878958231359, 0.1775791646272, 0.08878958231359, -1.448407223906, 0.6066550227796},
        {1, -2, 1, -1.901800442637, 0.9086443712291},
    },
    { // white 2650–9500 Hz
        {0.2213556287228, 0.4427112574457, 0.2213556287228, -0.6085755904243, 0.4120793421527},
        {1, -2, 1, -1.570030420298, 0.6996377623959},
    },
    { // white 25–160 Hz
        {0.0009755016904868, 0.001951003380974, 0.0009755016904868, -1.978966398261, 0.9793132814742},
        {1, -2, 1, -1.995907437611, 0.9959208122505},
    },
    { // white 260–380 Hz
        {0.0008186441523035, 0.001637288304607, 0.0008186441523035, -1.985266911196, 0.9874737462004},
        {1, -2, 1, -1.989152958473, 0.990436973393},
    },
    { // white 900–7000 Hz
        {0.1936027453939, 0.3872054907878, 0.1936027453939, -0.9201439629168, 0.3825067099613},
        {1, -2, 1, -1.84082678259, 0.8564000249718},
    },
    { // brown 30–15500 Hz
        {17.4762170939, 34.9524341878, 17.4762170939, 0.5402385707077, 0.2241779151173},
        {1, -2, 1, -1.994446406075, 0.9944618221623},
    },
};
typedef struct {double centre,level,pace;} ScWave;
typedef struct {
    ScBand bands[9];
    double pink[12],brown,phase,echo[8192];
    double env[4],step[4];
} ScChannel;
typedef struct ScSynth {
    uint64_t exportFrames; // Zero during normal playback.
    int holdLevels;
    uint32_t random;
    uint64_t frame,elapsed;
    ScGrove grove;
    ScAbbey abbey;
    ScChant chant;
    WorldState world;
    ScSpace space;
    ScEq eq;
    SceneClip clip;
    SceneClipCursor cursor;
    unsigned clipRevision;
    double clipRamp;
    double target[SC_COUNT];
    int program;
    double control[SC_COUNT],colour[3],alpha[12],weight[12],sharedPink[12];
    ScChannel ch[2];
    ScWave waves[3];
    double hum,dripPhase,dripAge,dripPan,dripHz,nextDrip;
    double rainPhase,rainAge,rainPan,rainHz,nextDrop;
    double nextStorm,thunder,thunderStep;
    unsigned echoes;
} ScSynth;

static double sc_random(ScSynth *s){
    uint32_t v=s->random;
    v^=v<<13;v^=v>>17;v^=v<<5;s->random=v;
    return v*(1.0/4294967296.0);
}
static double sc_white(ScSynth *s){
    return 2*(sc_random(s)+sc_random(s)+sc_random(s))-3;
}
static double sc_band(ScChannel *ch,int band,double x){
    for(int k=0;k<2;k++){
        const ScFilter *f=&sc_filters[band][k];
        ScMemory *m=&ch->bands[band].section[k];
        double y=f->b0*x+m->a;
        m->a=f->b1*x-f->a1*y+m->b;
        m->b=f->b2*x-f->a2*y;
        x=y;
    }
    return x;
}
static double sc_pink(ScSynth *s,double *memory,double noise){
    double sum=0;
    for(int i=0;i<12;i++){
        memory[i]+=s->alpha[i]*(noise-memory[i]);
        sum+=memory[i]*s->weight[i];
    }
    return sum;
}
static void sc_restart(ScSynth *s,const SceneMix *mix){
    s->chant.restart=1;
    s->program=mix->program;
    s->elapsed=0;
    s->cursor=(SceneClipCursor){0};
    s->clipRamp=0;
    sc_targets(mix,0,s->target);
    if(mix->program!=SC_STEADY)
        s->nextStorm=(double)s->frame/SC_RATE+scene_seconds[mix->program]*(20.0/45);
    else s->nextStorm=(double)s->frame/SC_RATE+4;
}
static void sc_init(ScSynth *s,const SceneMix *mix,uint32_t seedValue){
    memset(s,0,sizeof(*s));s->random=seedValue?seedValue:1;
    for(int i=0;i<12;i++){
        s->alpha[i]=1-exp(-sc_tau*(12<<i)/SC_RATE);
        s->weight[i]=pow(s->alpha[i],-.535);
    }
    sc_restart(s,mix);
    memcpy(s->control,s->target,sizeof(s->control));
    s->world.seed=s->random;
    s->world.score=mix->world.enabled?mix->world.score*.01:1;
    s->grove.seed=s->random;
    s->abbey.seed=s->random;
    s->chant.seed=s->random;
    sc_eq_target(&s->eq,mix,1);
    s->grove.nextBird=1.6;
    s->colour[mix->colour]=1;
    s->waves[0]=(ScWave){-1,.74,.96};
    s->waves[1]=(ScWave){3.8,.85,1.14};
    s->waves[2]=(ScWave){11.6,1.03,.96};
    s->nextDrip=1.3;s->nextDrop=.2;
    s->dripAge=s->rainAge=1;
}
static double sc_bell(double t,double rise,double fall){
    double x=t/(t<0?rise:fall);
    return exp(-.5*x*x);
}
// The swell precedes the breaker, followed by two brighter layers of foam.
// Move the crests slightly across the stereo field and vary each arrival.
static void sc_weather(ScSynth *s,double time){
    if(time>s->waves[1].centre){
        s->waves[0]=s->waves[1];s->waves[1]=s->waves[2];
        s->waves[2]=(ScWave){s->waves[1].centre+4.8+3.8*sc_random(s),
                             .56+.54*sc_random(s),.78+.49*sc_random(s)};
    }
    for(int k=0;k<2;k++){
        ScChannel *c=s->ch+k;
        double v[4]={0},side=k?1:-1;
        for(int i=0;i<3;i++){
            ScWave w=s->waves[i];
            double t=(time-w.centre)/w.pace;
            v[0]+=w.level*sc_bell(t+.75-side*.13,1.5,1.8);
            v[1]+=w.level*sc_bell(t-side*.22,.83,1.68);
            v[2]+=w.level*sc_bell(t-.45-side*.25,.45,1.48);
            v[3]+=w.level*sc_bell(t-1.34-side*.21,.82,1.43);
        }
        for(int j=0;j<4;j++)c->step[j]=(v[j]-c->env[j])/SC_STEP;
    }
    double t=time-s->nextStorm;
    double roll=sc_bell(t,.38,1.6)+.69*sc_bell(t-1.53,.29,1.85)+.41*sc_bell(t-3.6,.6,1.4);
    s->thunderStep=(roll-s->thunder)/SC_STEP;
    if(t>12)s->nextStorm+=22+38*sc_random(s);
}
static double sc_sine(double *phase,double hz){
    *phase+=hz/SC_RATE;
    if(*phase>=1)*phase-=1;
    return sin(sc_tau * *phase);
}
// CluckingSleep-inspired falling stone-hall drips, rain ticks and warm hum.
static double sc_drop(ScSynth *s,double t,int hall){
    double *next=hall?&s->nextDrip:&s->nextDrop;
    double *age=hall?&s->dripAge:&s->rainAge;
    double *pan=hall?&s->dripPan:&s->rainPan;
    double *phase=hall?&s->dripPhase:&s->rainPhase;
    double *hz=hall?&s->dripHz:&s->rainHz;
    if(t>=*next){
        *next=t+(hall?1.4+4*sc_random(s):.012-log(1-sc_random(s))/12);
        *age=*phase=0;*pan=.15+.7*sc_random(s);
        *hz=hall?900+700*sc_random(s):1800+4200*sc_random(s);
    }
    double x=*age/(hall?.11:.025);
    if(x>=1)return 0;
    *age+=1.0/SC_RATE;
    double f=hall?*hz/(1+2*x):*hz*(1+.12*x);
    return sc_sine(phase,f)*exp(-6*x)*fmin(1,x*25);
}
static void sc_render(ScSynth *s,const SceneMix *mix,float *out,unsigned frames){
    if(s->program!=mix->program)sc_restart(s,mix);
    uint64_t duration=(uint64_t)scene_seconds[mix->program]*SC_RATE;
    uint64_t limit=s->exportFrames?s->exportFrames:duration;
    for(unsigned n=0;n<frames;n++,s->frame++,s->elapsed++){
        if(limit && s->elapsed>=limit){
            memset(out,0,2*(frames-n)*sizeof(float));
            return;
        }
        if(!s->holdLevels && s->elapsed%SC_STEP==0){
            uint64_t position=s->exportFrames?s->elapsed*duration/s->exportFrames:s->elapsed;
            sc_targets(mix,position,s->target);
            // Export owns both fades. Scale only the layer automation.
            if(s->exportFrames)s->target[SC_MASTER]=mix->value[SC_MASTER];
        }
        double t=(double)s->frame/SC_RATE;
        if(s->frame%SC_STEP==0){
            wf_target(&s->world,&mix->world);
            sc_weather(s,t);
            sc_eq_target(&s->eq,mix,0);
        }
        double *p=s->control;
        for(int i=0;i<SC_SUB;i++){
            p[i]+=(s->target[i]-p[i])*.001;
            if(fabs(s->target[i]-p[i])<.00001)p[i]=s->target[i];
        }
        for(int i=0;i<3;i++)s->colour[i]+=((mix->colour==i)-s->colour[i])*.001;
        double common=sc_pink(s,s->sharedPink,sc_white(s));
        double rain=sc_drop(s,t,0),drip=sc_drop(s,t,1);
        double hum=sc_sine(&s->hum,120+.38*sin(sc_tau*.25*t));
        hum+=.36*sin(sc_tau*240*t)+.16*sin(sc_tau*360*t);
        s->thunder+=s->thunderStep;
        double roll=sc_white(s);
        double imported[2]={0};
        if(s->clip.pcm){
            unsigned fade=(unsigned)mix->value[SC_FADE]*(CLIP_RATE/10);
            clip_next(&s->cursor,&s->clip,fade,imported);
            s->clipRamp=fmin(1,s->clipRamp+1.0/960);
        }
        double grove[2]={0};
        if(p[SC_WIND] || p[SC_BIRDS] || p[SC_GLASS] || p[SC_SCRATCH])
            sc_grove(&s->grove,t,p,grove);
        double music[2]={0},bass=0,pair[2],send[2];
        if(p[SC_MONK] || p[SC_CHOIR] || p[SC_DEEP] || p[SC_MUSIC])
            sc_abbey(&s->abbey,p,music,&bass);
        double score=mix->world.enabled?mix->world.score*.01:1;
        if(score!=s->world.score)s->world.score+=.001*(score-s->world.score);
        if(s->world.score!=1){music[0]*=s->world.score;music[1]*=s->world.score;bass*=s->world.score;}
        if(mix->chant.mode || s->chant.options.mode)sc_chant(&s->chant,&mix->chant,music);
        for(int k=0;k<2;k++){
            ScChannel *c=&s->ch[k];
            for(int j=0;j<4;j++)c->env[j]+=c->step[j];
            double white=sc_white(s),pink=sc_pink(s,c->pink,white);
            c->brown+=.003*(white-c->brown);
            double noise=s->colour[0]*sc_band(c,0,.75*common+.66*pink)+
                         s->colour[1]*sc_band(c,8,c->brown)+s->colour[2]*white;
            double wash=sc_white(s),foam=sc_white(s);
            double sea=.82*sc_band(c,1,.88*common+.47*pink)*(.36+c->env[0])+
                       .71*sc_band(c,2,.46*common+.89*pink)*(.12+c->env[1])+
                       .43*sc_band(c,3,wash)*c->env[2]+
                       .19*sc_band(c,4,foam)*c->env[3];
            double rainBed=.48*sc_band(c,7,sc_white(s))+2*rain*(k?s->rainPan:1-s->rainPan);
            double thunder=sc_band(c,5,roll)*s->thunder;
            unsigned delay=k?7481:5897;
            unsigned at=(s->echoes-delay)&8191;
            double dry=drip*(k?s->dripPan:1-s->dripPan),echo=c->echo[at];
            c->echo[s->echoes]=dry+.69*echo+.15*c->echo[(at-1)&8191];
            double hall=2.4*(dry+echo)+.24*sc_band(c,6,sc_white(s))*(.75+.22*sin(.57*t));
            double tone=sc_sine(&c->phase,p[SC_BASE]+k*p[SC_DELTA]/100);
            double x=sea*p[SC_OCEAN]/65+.34*noise*p[SC_NOISE]/48+
                     .14*tone*p[SC_TONE]/30+rainBed*p[SC_RAIN]/65+
                     thunder*p[SC_THUNDER]/70+.5*hum*p[SC_HUM]/50+hall*p[SC_HALL]/65;
            x+=grove[k];
            // Add before master gain, timeline fade and the shared soft limiter.
            if(s->clip.pcm)x+=imported[k]*s->clipRamp*p[SC_CLIP]/10;
            // Keep the binaural pair out of the cross-channel sends and
            // the sub-bass centred. Each dry path still reaches the EQ.
            send[k]=x-.14*tone*p[SC_TONE]/30+music[k];
            pair[k]=x+music[k]+bass;
        }
        sc_space(&s->space,p,send,pair);
        wf_render(&s->world,&mix->world,pair);
        double gain=.078*(p[SC_MASTER]/55)*(s->exportFrames?1:fmin(1,t/3));
        pair[0]*=gain;pair[1]*=gain;
        sc_eq_tick(&s->eq,pair);
        for(int k=0;k<2;k++){
            double x=pair[k];
            if(fabs(x)>.65){
                double excess=fabs(x)-.65;
                x=copysign(.65+.25*excess/(.25+excess),x);
            }
            *out++=(float)x;
        }
        s->echoes=(s->echoes+1)&8191;
    }
}
