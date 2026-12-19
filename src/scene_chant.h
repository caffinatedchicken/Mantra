/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
// Each slot contains one sung vowel plus two seconds for breath and space.
// All timing, filter histories and the noise source travel with a FLAC snapshot.
typedef struct {double b,c,d,y,z;} ChantPole;
typedef struct {
    double phase,rate,previous[2],air,breath,low;
    double level,step,noise,noiseStep;
    ChantPole pole[4];
} ChantVoice;
typedef struct {
    ChantOptions options;
    ChantVoice voices[3];
    uint32_t seed;
    unsigned frame;
    int slot,restart;
    double gain,bowlHz,bowlGain;
} ScChant;

static double chant_random(ScChant *s){
    s->seed=1664525u*s->seed+1013904223u;
    return s->seed/2147483648.0-1;
}
// Move the resonances of the vocal tract from the initial consonant
// through the sustained vowel to the softer, closed nasal ending.
static void chant_shape(ChantVoice *v,int sound,double t,double d,double scale,double tail,double resonance){
    static const double start[CH_MODES][4]={
        {0},{0},{355,1090,2770,3560},{265,1060,2100,3560},{385,1210,1620,3400},
        {265,2260,3020,3650},{680,1110,2370,3300},{490,860,2350,3200},{680,1110,2370,3300}
    };
    static const double open[]={675,1130,2410,3340},roundO[]={365,690,2250,3140};
    static const double nasal[]={245,1000,2040,3100},width[]={100,130,165,240};
    static const double weight[]={1,.66,.28,.12},closed[]={1.21,.17,.08,.04};
    double vowel=sc_rise(t,sound==CH_OM?.18*d:.09,sound==CH_OM?.52*d:sound==CH_YAM?.39:.26);
    double close=sound==CH_AH?0:sc_rise(t,d*(1-tail)-.17,d*(1-tail)+.22);
    for(int i=0;i<4;i++){
        double hz=start[sound][i]*(1-vowel)+(sound==CH_OM?roundO[i]:open[i])*vowel;
        // Let the mouth gradually round as the note continues.
        hz*=1-.057*sc_rise(t,.38,d*.72);
        hz=scale*(hz+(nasal[i]-hz)*close);
        double w=sc_tau*hz/SC_RATE;
        double alpha=sin(w)*width[i]*(1.4-.8*resonance)/(2*hz);
        ChantPole *f=&v->pole[i];
        double body=1.48-.5*(1-sc_rise(t,.11,.39));
        if(sound==CH_OM)body=1.07;
        f->b=alpha/(1+alpha)*(weight[i]*body*(1-close)+closed[i]*.49*close);
        f->c=2*cos(w)/(1+alpha);
        f->d=(alpha-1)/(1+alpha);
    }
}
static void chant_tick(ChantVoice *v,const ChantOptions *c,int sound,double t,int index,int slot){
    int high=c->voice==CH_HIGH || index==2;
    double d=c->value[CH_SECONDS],tail=c->value[CH_TAIL]*.01;
    double resonance=c->value[CH_RESONANCE]*.01;
    double offset=.89*slot+2.42*index;
    double breath=abbey_envelope(t+.91,.78,.26,.39);
    double onset=1-sc_rise(t,.075,.23);
    double level=abbey_envelope(t,d,.065,.63);
    level*=1+.04*sin(3.9*t+offset)+.032*sin(7.33*t+offset)-.09*sc_rise(t,.8,d);
    double pitch=c->value[CH_PITCH]*(high?2:1)*(index==1?.994:index==2?1.003:1);
    // A soft pitch scoop and independent vibrato for the three singers.
    double bend=-.036*(1-sc_rise(t,0,.26))-.023*sc_rise(t,d-.7,d);
    bend+=.003*sin(4*t+offset)+.002*sin(1.63*t+offset);
    bend+=.004*sin(sc_tau*(4.7+.17*index)*t+offset)*sc_rise(t,.45,1.3);
    v->rate=pitch*(1+bend)/SC_RATE;
    double noise=.034*level+.26*breath;
    if(sound==CH_HAM || sound==CH_VAM){
        noise+=(sound==CH_HAM?1.55:.58)*level*onset;
        level*=1-(sound==CH_HAM?.99:.67)*onset;
    }else if(sound==CH_RAM && t>=0 && t<.18){
        double trill=sin(sc_tau*12*t);
        level*=1-.88*trill*trill*(1-sc_rise(t,.105,.18));
    }
    v->noiseStep=(noise-v->noise)/SC_STEP;
    v->step=(level-v->level)/SC_STEP;
    chant_shape(v,sound,t,d,(high?1.18:1)*(index==1?.967:1),tail,resonance);
}
static double chant_tone(ScChant *s,ChantVoice *v,int sound){
    v->level+=v->step;v->noise+=v->noiseStep;
    v->phase+=v->rate;
    if(v->phase>=1)v->phase-=1;
    double phase=v->phase;
    double glottal=phase<.46?sin(sc_tau*.5*phase/.46)/.46:
                   phase<.606?-sin(sc_tau*.5*(phase-.46)/.146)/.146:0;
    double white=chant_random(s);
    v->air+=.48*(white-v->air);
    v->low+=.07*(v->air-v->low);
    double air=(v->air-v->low)*v->noise;
    double x=glottal*v->level+air;
    double diff=x-v->previous[1];
    v->previous[1]=v->previous[0];v->previous[0]=x;
    double out=0;
    for(int i=0;i<4;i++){
        ChantPole *f=&v->pole[i];
        double y=f->b*diff+f->c*f->y+f->d*f->z;
        f->z=f->y;f->y=y;
        out+=y;
    }
    v->breath+=.38*(out-v->breath);
    return v->breath+.23*v->level*sin(sc_tau*phase)+(sound==CH_VAM?.34:.12)*air;
}

static int chant_changed(const ChantOptions *a,const ChantOptions *b){
    return a->mode!=b->mode || a->voice!=b->voice || a->repeats!=b->repeats ||
           a->value[CH_SECONDS]!=b->value[CH_SECONDS] || a->crown!=b->crown || a->loop!=b->loop;
}
static void sc_chant(ScChant *s,const ChantOptions *next,double stereo[2]){
    // Fade down to restart just this layer on structural edits. Do not
    // restart the clip, environment timeline or the Abbey score.
    if(s->restart || chant_changed(&s->options,next)){
        if(s->gain>.001)s->gain-=.001;
        else{
            s->gain=0;s->frame=0;s->slot=0;s->restart=0;
            memset(s->voices,0,sizeof(s->voices));
            s->options=*next;
        }
    }else{
        s->options=*next;
        s->gain+=(next->value[CH_LEVEL]*.01-s->gain)*.001;
    }
    const ChantOptions *c=&s->options;
    if(c->mode==CH_OFF || s->slot>=chant_length(c))return;
    int sound=chant_sound(c,s->slot);
    double seconds=(double)s->frame/SC_RATE;
    if(sound!=CH_OFF){
        int count=c->voice==CH_GROUP?3:1;
        for(int i=0;i<count;i++){
            ChantVoice *v=&s->voices[i];
            if(!(s->frame%SC_STEP))chant_tick(v,c,sound,seconds-1.52-.087*i,i,s->slot);
            double x=chant_tone(s,v,sound)*s->gain;
            double pan=i==1?-.53:i==2?.53:0;
            x*=count==1?1.25:i==0?.89:i==1?.57:.36;
            stereo[0]+=x*(1-pan);stereo[1]+=x*(1+pan);
        }
        if(!s->frame)s->bowlHz=3*c->value[CH_PITCH];
        s->bowlGain+=.001*((c->bowls?1:0)-s->bowlGain);
        if(s->bowlGain>1e-6 && s->slot%chant_reps[c->repeats]==0 && seconds<4){
            double angle=sc_tau*s->bowlHz*seconds;
            double ring=sin(angle)+.48*sin(angle*1.013)+.25*sin(angle*2.71)+.11*sin(angle*5.19);
            ring*=.22*s->gain*s->bowlGain*abbey_envelope(seconds,4,.034,.8)*exp(-seconds*1.05);
            stereo[0]+=ring;stereo[1]+=ring;
        }
    }
    if(++s->frame==(unsigned)(c->value[CH_SECONDS]+2)*SC_RATE){
        s->frame=0;
        if(++s->slot==chant_length(c) && c->loop)s->slot=0;
    }
}
