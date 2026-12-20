/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
// The Sunken Abbey. Time in the score is measured in 5 ms control ticks.
// The entire score is value state so a live export can continue mid-phrase.
enum { ABBEY_STEP=1500, ABBEY_TABLE=256 };
typedef struct {
    double phase,rate,pan,level,length,drift,shape,vibrato;
    double gain,gainStep,open,openStep,increment;
    int age,note;
    float vowel[2][ABBEY_TABLE];
} ScVoice;
typedef struct {double phase,rate,gain,step;} ScString;
typedef struct {
    ScString pad[4][2],bass;
    int age;
} ScChord;
typedef struct {ScString note;double pan;int age;} ScBell;
typedef struct {
    uint32_t seed;
    unsigned clock,beat,step;
    int chord;
    ScVoice voice[21];
    ScChord chords[2];
    ScBell bell[3];
    float sine[2048];
} ScAbbey;
static const int abbey_notes[][5]={
    {26,50,57,62,69},{34,50,53,57,65},{29,48,53,57,64},{24,48,55,62,67},
    {26,50,53,57,64},{31,50,55,58,65},{34,50,53,60,65},{24,48,55,60,62},
    {33,48,52,55,64},{34,50,53,57,65},{26,50,55,57,62},{26,50,53,57,62}
};
static double abbey_random(ScAbbey *a){
    a->seed=1664525u*a->seed+1013904223u;
    return a->seed/4294967296.0;
}
static double abbey_hz(int m){return 432*exp2((m-69)/12.0);}
static double abbey_envelope(double t,double d,double rise,double fall){
    return sc_rise(t,0,rise)*sc_rise(d-t,0,fall);
}
static double abbey_read(const float *table,int size,double phase){
    double x=phase*size;
    int i=(int)x;
    double first=table[i&(size-1)];
    return first+(table[(i+1)&(size-1)]-first)*(x-i);
}
// Precompute a pair of vowel cycles at each new breath. The source is
// the derivative of a rounded glottal pulse, shaped by vocal resonances.
typedef struct {double hz,width,gain;} ScFormant;
static void abbey_vowels(ScVoice *v,int monk,double hz,double scale){
    static const ScFormant formants[4][5]={
        {{248,70,1.1},{780,90,.16},{1250,180,.09},{2440,190,.055}},
        {{410,95,1},{755,100,.32},{2050,180,.08},{2650,190,.055}},
        {{330,110,1},{760,125,.53},{2180,140,.13},{2900,220,.065}},
        {{540,148,1},{930,143,.55},{2320,155,.18},{2880,230,.12},{3530,240,.055}}
    };
    double source[ABBEY_TABLE];
    for(int i=0;i<ABBEY_TABLE;i++){
        double t=(double)i/ABBEY_TABLE;
        source[i]=t<.46?sin(sc_tau*.5*t/.46)/.46:
                  t<.606?-sin(sc_tau*.5*(t-.46)/.146)/.146:0;
    }
    for(int k=0;k<2;k++){
        float *table=v->vowel[k];
        memset(table,0,sizeof(v->vowel[k]));
        for(int j=0;j<5;j++){
            ScFormant f=formants[(monk?0:2)+k][j];
            if(!f.gain)continue;
            double w=sc_tau*f.hz*scale/(ABBEY_TABLE*hz);
            double alpha=sin(w)*f.width/(2*f.hz);
            double b=alpha*f.gain/(1+alpha),c=2*cos(w)/(1+alpha),d=(alpha-1)/(1+alpha);
            // Settle the resonator on the periodic input before storing it.
            int cycles=2+(int)(3*hz/f.width);
            double u=0,z=0;
            for(int n=0;n<cycles;n++)for(int i=0;i<ABBEY_TABLE;i++){
                double y=b*(source[i]-source[(i+ABBEY_TABLE-2)%ABBEY_TABLE])+c*u+d*z;
                z=u;u=y;
                if(n==cycles-1)table[i]+=(float)y;
            }
        }
        double energy=0;
        for(int i=0;i<ABBEY_TABLE;i++)energy+=table[i]*table[i];
        double gain=sqrt(ABBEY_TABLE/fmax(energy,1e-8));
        for(int i=0;i<ABBEY_TABLE;i++)table[i]*=(float)gain;
    }
}
static void abbey_breath(ScAbbey *a,ScVoice *v,int index){
    int monk=index<5;
    if(monk){
        static const int notes[]={38,38,45,50,45};
        static const double levels[]={1,.74,.51,.44,.37},pan[]={-.12,.15,.28,-.38,-.32};
        v->note=notes[index];
        if(index==1 && abbey_notes[a->chord][1]==48)v->note=36;
        if(index==3)v->note=abbey_notes[a->chord][1];
        if(v->note==45 && (a->chord==3 || a->chord==5 || a->chord==7))v->note=43;
        v->level=levels[index];v->pan=pan[index];
    }
    double hz=abbey_hz(v->note);
    double scale=(.95+.1*abbey_random(a))*fmin(1.29,fmax(.9,pow(hz/124,.133)));
    abbey_vowels(v,monk,hz,scale);
    v->rate=hz/SC_RATE*(.9965+.007*abbey_random(a));
    v->phase=abbey_random(a);
    v->length=monk?6.8+5*abbey_random(a):8.9+2.6*abbey_random(a);
    v->shape=.42+.53*abbey_random(a);
    v->drift=sc_tau*abbey_random(a);
    v->vibrato=4.4+1.1*abbey_random(a);
    v->gain=v->open=0;
}
static void abbey_phrase(ScAbbey *a){
    unsigned step=a->step%12,bank=a->step%2;
    // Keep the cadence. On later passes allow related substitutions.
    a->chord=(int)step;
    if(a->step>=12 && step>0 && step<10 && abbey_random(a)<.38)
        a->chord=(int)(1+9*abbey_random(a));
    const int *notes=abbey_notes[a->chord];
    ScChord *ch=&a->chords[bank];
    ch->age=0;
    ch->bass.rate=abbey_hz(notes[0])/SC_RATE;
    for(int i=0;i<4;i++){
        for(int k=0;k<2;k++){
            ScString *s=&ch->pad[i][k];
            s->rate=abbey_hz(notes[i+1])/SC_RATE*(1+(k?1:-1)*(.0016+.0022*abbey_random(a)));
            s->phase=abbey_random(a);
            ScVoice *v=&a->voice[5+8*bank+2*i+k];
            v->age=-(int)(1+340*abbey_random(a)+i*4);
            v->note=notes[i+1];
            v->level=(.85-.13*i)*(.8+.3*abbey_random(a));
            v->pan=(i%2?.28:-.28)+(k?.39:-.39);
        }
    }
    ScBell *bell=&a->bell[a->step%3];
    bell->age=-250-(int)(550*abbey_random(a));
    bell->pan=1.2*abbey_random(a)-.6;
    bell->note.rate=abbey_hz(notes[2+(int)(3*abbey_random(a))]+12)/SC_RATE;
    if(!a->step || abbey_random(a)<.3)bell->note.rate=0;
    ++a->step;
}
static void abbey_tick(ScAbbey *a){
    if(!a->beat)abbey_phrase(a);
    if(++a->beat==ABBEY_STEP)a->beat=0;
    for(int i=0;i<21;i++){
        ScVoice *v=a->voice+i;
        if(!v->note || ++v->age<0)continue;
        int monk=i<5;
        if(!v->age)abbey_breath(a,v,i);
        double t=.005*v->age,d=v->length;
        if(t>=d+.01){
            v->gain=v->gainStep=0;
            if(monk)v->age=-30-(int)(100*abbey_random(a));
            else v->note=0;
            continue;
        }
        double wobble=v->drift+t*.86;
        double vibrato=sin(sc_tau*t*v->vibrato+.4*sin(wobble));
        v->increment=v->rate*(1+.002*sin(wobble*1.72)-.013*exp(-t/.22)+
            (monk?.0035:.0075)*vibrato*(.5+.45*sin(wobble))*sc_rise(t,0,1.1));
        double gain=v->level*abbey_envelope(t,d,monk?.94:2.4,monk?1.9:3.1)*(1+.065*sin(wobble*3.1));
        double open=(.13+v->shape*(.5-.5*cos(sc_tau*t/d*.87)))*(monk?.52:1);
        v->gainStep=(gain-v->gain)/SC_STEP;
        v->openStep=(open-v->open)/SC_STEP;
    }
    for(int b=0;b<2;b++){
        ScChord *ch=a->chords+b;
        double t=.005*ch->age++;
        ch->bass.step=(abbey_envelope(t,11,3.15,3.8)-ch->bass.gain)/SC_STEP;
        for(int i=0;i<4;i++)for(int k=0;k<2;k++){
            ScString *s=&ch->pad[i][k];
            s->step=((.87-.12*i)*abbey_envelope(t-.15*i,13,5.6,6.1)-s->gain)/SC_STEP;
        }
    }
    for(int i=0;i<3;i++){
        ScBell *b=&a->bell[i];
        if(!b->note.rate)continue;
        double t=.005*b->age++;
        double g=t>0?abbey_envelope(t,8.5,.045,1.8)*exp(-t/2.42):0;
        b->note.step=(g-b->note.gain)/SC_STEP;
    }
}
static double abbey_string(ScAbbey *a,ScString *s,double second,double third){
    s->gain+=s->step;
    s->phase+=s->rate;
    if(s->phase>=1)s->phase-=1;
    double x=abbey_read(a->sine,2048,s->phase);
    return s->gain*(x+second*abbey_read(a->sine,2048,s->phase*2)+third*x*(3-4*x*x));
}
static void sc_abbey(ScAbbey *a,const double *p,double stereo[2],double *bass){
    if(!a->step){
        for(int i=0;i<2048;i++)a->sine[i]=(float)sin(sc_tau*i/2048);
        for(int i=0;i<5;i++){a->voice[i].note=38;a->voice[i].age=-1-i*246;}
    }
    if(!a->clock)abbey_tick(a);
    if(++a->clock==SC_STEP)a->clock=0;
    for(int i=0;i<21;i++){
        ScVoice *v=&a->voice[i];
        if(!v->note || v->age<0)continue;
        v->gain+=v->gainStep;v->open+=v->openStep;
        v->phase+=v->increment;
        if(v->phase>=1)v->phase-=1;
        double closed=abbey_read(v->vowel[0],ABBEY_TABLE,v->phase);
        double opened=abbey_read(v->vowel[1],ABBEY_TABLE,v->phase);
        double x=closed+(opened-closed)*v->open+.19*abbey_read(a->sine,2048,v->phase);
        x*=v->gain*(i<5?.0055*p[SC_MONK]:.0049*p[SC_CHOIR]);
        stereo[0]+=x*(1-.76*v->pan);stereo[1]+=x*(1+.76*v->pan);
    }
    for(int b=0;b<2;b++){
        ScChord *ch=a->chords+b;
        *bass+=.014*p[SC_DEEP]*abbey_string(a,&ch->bass,.25,.115);
        for(int i=0;i<4;i++)for(int k=0;k<2;k++){
            double x=.005*p[SC_MUSIC]*abbey_string(a,&ch->pad[i][k],.21,.11);
            stereo[k]+=x;stereo[1-k]+=.32*x;
        }
    }
    for(int i=0;i<3;i++){
        ScBell *b=&a->bell[i];
        if(!b->note.rate)continue;
        double x=.005*p[SC_MUSIC]*abbey_string(a,&b->note,.39,.11);
        stereo[0]+=x*(1-b->pan);stereo[1]+=x*(1+b->pan);
    }
}
