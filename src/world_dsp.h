/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
// Owned entirely by ScSynth, including a separate random stream per voice.
// One retiring voice per slot gives room for overlapping scene changes.
typedef struct {
    double low,band;
} WfBand;
typedef struct {
    double level,goal,pitch,phase,timbre;
    unsigned left,syllables;
    WfBand chest,mouth,air;
} WfTalk;
typedef struct {
    double x,y,step,damping;
} WfBubble;
typedef struct {
    union {
        WfTalk talk[6];
        WfBubble bubble[10];
    };
    WorldLayer spec;
    uint32_t seed;
    double gain,goal,step,pan,level,pitch,age,length,next,cycle,move;
    double a,b,c,low,mid,air,filter,force;
    double bass,body,soft,gust,target,detail;
    unsigned hold;
} WorldVoice;
typedef struct {
    WorldVoice voice[WF_SLOTS][2];
    uint32_t seed;
    double score;
    unsigned count;
    ScRoom room;
    int tail;
} WorldState;
static double wf_rand(WorldVoice *v){
    uint32_t x=v->seed;x^=x<<13;x^=x>>17;x^=x<<5;v->seed=x;
    return x*(1.0/4294967296.0);
}
static double wf_osc(double *p,double f){
    *p+=f/SC_RATE;
    if(*p>=1)*p-=1;
    return sin(sc_tau * *p);
}
static double wf_swell(double t,double attack,double decay){
    return t<0?0:fmin(1,t/attack)*exp(-t/decay);
}
static void wf_trigger(WorldVoice *v){
    const int *s=v->spec.v;
    double variation=s[W_VARIATION]*.01,activity=s[W_ACTIVITY]*.01;
    v->pitch=1+.24*variation*(wf_rand(v)-.5);
    v->level=1-.42*variation*wf_rand(v);
    v->move=(wf_rand(v)-.5)*.62*variation;
    // Keep both river banks balanced. Variation still affects the current
    // and bubble density without moving a whole bank on every restart.
    if(v->spec.kind==W_RIVER){v->level=.88;v->move=0;}
    v->age=0;
    double length=3.0,gap=1;
    switch(v->spec.kind){
    case W_TRAIL:case W_STONE:case W_HOOF:length=.36;gap=.065+.40*(1-activity);break;
    case W_HEART:case W_DRUM:length=.54;gap=.04+.60*(1-activity);break;
    case W_DRIP:case W_BIRD:case W_CHAIN:case W_SPRITE:length=.95;break;
    case W_BOWL:case W_BELL:case W_ROAR:length=5.5;break;
    default:if(!world_event(v->spec.kind))length=4+5*wf_rand(v)*variation;break;
    }
    v->length=length;
    if(v->spec.intermittent)
        gap+=.2+(1-activity)*(1-activity)*(1+variation*wf_rand(v)*3)*(gap==1?12:.6);
    else if(gap==1)gap=.08+.72*(1-activity);
    v->next=length+gap*(1+variation*(wf_rand(v)-.5));
}
// Static calibration keeps silence between cues. Do not ride the gain
// during quiet passages or normalise each block of a live mix.
static double wf_trim(int kind){
    switch(kind){
    case W_FIRE:case W_LEAVES:return 1.62;
    case W_FOREST:case W_RIVER:case W_ROAR:return 1.45;
    case W_WOOD:case W_DOOR:case W_CART:case W_SPRITE:return 1.36;
    case W_RUIN:case W_LIGHT:case W_VENT:case W_DRAGON:return 1.19;
    case W_TEMPLE:case W_CHANT:case W_FORGE:case W_DRUM:return .63;
    case W_MARKET:case W_STORM:case W_CRYSTAL:return .78;
    case W_TAVERN:case W_PORTAL:case W_ALIEN:case W_FALLS:return .88;
    default:return 1;
    }
}
// A few overlapping bursts of distant conversation. Each speaker rests
// between phrases. Change the vocal resonances on syllable boundaries only.
static double wf_band(WfBand *b,double x,double f,double damping){
    b->low+=f*b->band;
    b->band+=f*(x-b->low-damping*b->band);
    return b->band;
}
static double wf_crowd(WorldVoice *v,double activity,double variation){
    double sum=0;
    for(int j=0;j<6;j++){
        WfTalk *q=v->talk+j;
        if(!q->left){
            if(q->syllables){
                --q->syllables;
                q->left=(unsigned)(SC_RATE*(.075+.18*wf_rand(v)));
                q->goal=.15+.85*wf_rand(v);
                q->pitch=(105+22*j)*(1+variation*.35*(wf_rand(v)-.5))/SC_RATE;
                q->timbre=wf_rand(v);
            }else{
                q->left=(unsigned)(SC_RATE*(.12+(.38+1.6*(1-activity))*wf_rand(v)));
                q->goal=0;
                q->syllables=2+(unsigned)(7*wf_rand(v));
            }
        }
        --q->left;
        q->level+=.0012*(q->goal*fmin(1,q->left/1200.)-q->level);
        if(q->level<.0001)continue;
        q->phase+=q->pitch;
        double pulse=0;
        if(q->phase>=1){
            q->phase-=.88+.24*wf_rand(v);
            pulse=5+4*wf_rand(v);
        }
        double x=pulse+2*wf_rand(v)-1;
        double chest=wf_band(&q->chest,x,.025+.003*j,.49);
        double mouth=wf_band(&q->mouth,x,.045+.051*q->timbre,.29);
        double air=wf_band(&q->air,x,.143+.086*(1-q->timbre),.24);
        sum+=q->level*(1.05*chest+.49*mouth+.105*air);
    }
    return sum;
}
// Air entrained by the current produces many brief, overlapping resonances.
// Retire the quietest one and start its replacement at zero amplitude.
static double wf_ripples(WorldVoice *v,double rate){
    WfBubble *b=v->bubble;
    if(wf_rand(v)*SC_RATE<rate){
        double quiet=1e9;
        WfBubble *q=b;
        for(int i=0;i<10;i++){
            double e=b[i].x*b[i].x+b[i].y*b[i].y;
            if(e<quiet){quiet=e;q=b+i;}
        }
        double size=wf_rand(v),power=wf_rand(v);
        q->step=(sc_tau/SC_RATE)*(440+2230*size*size);
        q->damping=.045+.115*wf_rand(v);
        q->x=0;
        q->y=(.11+.49*power*power)*(1-.25*size);
    }
    double sum=0;
    for(int i=0;i<10;i++){
        WfBubble *q=b+i;
        q->x+=q->step*q->y;
        q->y-=q->step*(q->x+q->damping*q->y);
        sum+=q->x;
    }
    return sum;
}
// Beds use slowly evolving filtered noise. Short gestures use paired impacts,
// falling resonances or inharmonic partials. No recorded speech or samples.
static double wf_sound(WorldVoice *v){
    int k=v->spec.kind;
    double t=v->age;
    v->age+=1.0/SC_RATE;
    int gesture=world_event(k);
    if(t>=v->next && (gesture || v->spec.intermittent)){wf_trigger(v);t=0;}
    if((gesture || v->spec.intermittent) && (t<0 || t>=v->length))return 0;
    double drive=v->force,f=v->pitch;
    double white=wf_rand(v)*2-1;
    v->low+=.012*(white-v->low);
    v->mid+=(.084+.10*drive)*(white-v->mid);
    v->air+=.48*(white-v->air);
    // A one-pole noise source leaks treble even from the "rumble" path.
    // Keep the bands separate and reserve bright attacks for short details.
    v->bass+=.023*(v->low-v->bass);
    v->body+=.107*(v->mid-v->body);
    v->soft+=.29*(v->air-v->soft);
    double rumble=v->bass*18,wind=(v->body-v->bass)*6,edge=(v->soft-v->body)*4;
    // Independent, irregular swells rather than a fixed noise floor.
    double activity=.01*v->spec.v[W_ACTIVITY],variation=.01*v->spec.v[W_VARIATION];
    if(!v->hold){
        v->hold=1+(unsigned)(SC_RATE*(.18+1.6*wf_rand(v))/(.75+activity));
        v->target=2*wf_rand(v)-1;
    }
    --v->hold;
    v->gust+=.00014*(v->target-v->gust);
    double drift=variation*v->gust;
    double motion=wf_osc(&v->cycle,(.045+.16*activity)*(1+.45*drift));
    double wave=.58+.24*motion+.13*sin(2*sc_tau*v->cycle)+.17*drift;
    double swell=1+.64*drift;
    double hit=wf_swell(t,.005,.09),tail=wf_swell(t,.015,.6),x=0;
    switch(k){
    case W_WIND:x=wave*(rumble+.20*wind+.40*wave*wf_osc(&v->a,235+125*wave+15*drift));break;
    case W_RIVER:{
        if(white>.99980)v->detail=wf_rand(v);
        v->detail*=.99978;
        double rate=(175+470*activity)*(1+.2*drift+variation*v->detail);
        swell=1+.32*drift;
        x=.35*wind+.072*edge+.155*rumble+wf_ripples(v,rate);
        break;
    }
    case W_FALLS:x=.57*rumble+.32*wind+.085*edge*wave;break;
    case W_FOREST:x=wave*(.85*rumble+.23*wind+.045*edge*wave);break;
    case W_LEAVES:{
        if(white>.99996-.00028*activity*wave)v->detail=.35+.65*wf_rand(v);
        v->detail*=.99965;
        x=(.12+wave*wave)*(.31*edge+.50*wind)*(.42+.33*sin(5*sc_tau*v->cycle)+v->detail);
        break;
    }
    case W_TRAIL:case W_STONE:case W_HOOF:{
        double second=wf_swell(t-(k==W_HOOF?.103:.062),.004,.04);
        double knock=wf_osc(&v->a,f*(k==W_HOOF?330:k==W_STONE?175:87)*(1+.25*hit));
        x=(hit+.68*second)*(1.2*knock+rumble+.32*wind);
        if(k==W_TRAIL)x+=.68*edge*wf_swell(t-.083,.04,.12);
        if(k==W_STONE)x+=.63*hit*wf_osc(&v->b,926*f);
        break;
    }
    case W_STORM:x=.16*wind+.055*edge*wave+rumble*(.55+1.18*pow(wave,6));break;
    case W_SEA:x=.63*rumble*(.45+wave)+wave*wave*(.45*wind+.12*edge);break;
    case W_BIRD:case W_SPRITE:{
        double a=wf_swell(t,.065,.09)+wf_swell(t-.29,.046,.09);
        x=1.5*a*wf_osc(&v->a,f*(k==W_BIRD?1770+970*a:790+400*sin(23*t)));break;
    }
    case W_CITY:x=.47*rumble+.11*wind+.37*wf_osc(&v->a,255+95*motion)*wave;break;
    case W_TAVERN:case W_MARKET:
        x=.26*rumble+.065*wind+(k==W_MARKET?1.32:.82)*wf_crowd(v,activity,variation);
        break;
    case W_FIRE:{
        if(white>.99988-.00046*drive*(.25+activity)*wave){
            v->b=.30+.70*wf_rand(v);
            v->c=320+920*wf_rand(v);
        }
        v->b*=.993;
        x=(.48*rumble+.096*wind)*(.62+.48*wave)+v->b*(1.04*edge+.74*wf_osc(&v->a,v->c*(.7+v->b)));break;
    }
    case W_FORGE:case W_CHAIN:case W_CRYSTAL:case W_BELL:case W_BOWL:{
        double hz=f*(k==W_FORGE?692:k==W_CHAIN?1140:k==W_CRYSTAL?860:k==W_BOWL?194:369);
        double e=wf_swell(t,k==W_BOWL?.18:.004,k==W_BOWL?2.1:k==W_BELL?1.3:k==W_CHAIN?.11:.64);
        if(k==W_CHAIN)e+=wf_swell(t-.128,.002,.1)+.52*wf_swell(t-.26,.002,.12);
        x=e*(wf_osc(&v->a,hz)+.46*wf_osc(&v->b,hz*2.71)+.24*wf_osc(&v->c,hz*4.13));
        if(k==W_FORGE || k==W_CHAIN)x+=1.25*hit*edge;
        break;
    }
    case W_WOOD:case W_DOOR:case W_CART:{
        double r=sin(t*(k==W_CART?44:15)+.48*wind);
        double freq=(k==W_CART?660:k==W_WOOD?138:286)*f*(1+.22*sin(t*3)+.085*r);
        x=sin(sc_tau*t/6)*(.25*wind+.50*wf_osc(&v->a,freq)+.26*wf_osc(&v->b,2.01*freq))*(.6+.4*r);
        if(k==W_CART)x+=.42*rumble*(1+r)*sin(sc_tau*t/6);
        break;
    }
    case W_DRAGON:case W_ROAR:case W_DRONE:case W_RUIN:{
        double p=wf_osc(&v->a,f*(k==W_DRONE?46:63+14*motion+2*wind));
        x=(.50*rumble+.10*wind+.64*p+.26*wf_osc(&v->b,94* f+wave))*(.42+.6*wave);
        if(k==W_ROAR)x*=1.8*wf_swell(t,.81,2.8)*(1+.38*wind);
        if(k==W_DRAGON)x=wave*(.44*wind+.66*rumble+.40*p);
        if(k==W_RUIN)x=.52*rumble+.11*wind+.27*wf_osc(&v->c,242+14*wave)*wave;
        break;
    }
    case W_PORTAL:case W_ALIEN:x=wave*(.10*wind+.62*wf_osc(&v->a,99+wave*56)+
        .51*wf_osc(&v->b,(k==W_ALIEN?430:211)+102*wf_osc(&v->c,1.3+wave)));break;
    case W_WHISPER:x=wf_swell(t,.37,1.0)*(.68*edge+.52*wind)*(1+.65*sin(17*t+sin(13*t)));break;
    case W_HEART:case W_DRUM:x=(hit+(k==W_HEART?.7*wf_swell(t-.20,.014,.076):.42*tail))*
        (1.75*wf_osc(&v->a,f*(k==W_HEART?52:85)*(1+.44*hit))+.43*rumble);break;
    case W_SHIP:case W_REACTOR:case W_MACHINE:case W_FRIDGE:case W_LIGHT:case W_VENT:{
        double hz=k==W_SHIP?42:k==W_REACTOR?59:k==W_MACHINE?81:k==W_FRIDGE?50:k==W_LIGHT?100:36;
        double motor=wf_osc(&v->a,hz+.38*motion)+.29*wf_osc(&v->b,2*hz+.64*wave);
        x=.29*rumble+.054*wind+.60*motor;
        if(k==W_VENT)x=.14*wind+.47*rumble+.17*motor;
        if(k==W_LIGHT)x=.35*motor+.18*wf_osc(&v->c,600)+.022*edge;
        if(k==W_MACHINE)x*=.73+.42*sin(65*sc_tau*v->cycle);
        if(k==W_REACTOR || k==W_FRIDGE)x*=.45+.62*wave;
        break;
    }
    case W_PA:x=tail*wf_osc(&v->a,659)+wf_swell(t-.49,.012,.72)*wf_osc(&v->b,494);break;
    case W_TEMPLE:case W_CHANT:x=(.42+.55*wave)*(.76*wf_osc(&v->a,109+.75*motion)
        +.44*wf_osc(&v->b,164+.62*wave)+.23*wf_osc(&v->c,k==W_CHANT?438+motion*3:221));break;
    case W_DRIP:x=1.38*hit*wf_osc(&v->a,1620*f/(1+10*t));break;
    }
    if(gesture || v->spec.intermittent)x*=fmin(1,t/.004)*fmin(1,(v->length-t)/(gesture?.065:.8));
    return x*(.48+drive)*v->level*(gesture?1:swell);
}
static void wf_target(WorldState *w,const WorldMix *m){
    w->count=0;
    for(int i=0;i<WF_SLOTS;i++){
        WorldVoice *v=w->voice[i];
        const WorldLayer *l=m->layer+i;
        if(v->spec.kind!=l->kind){
            if(v->spec.kind && v->gain>0)v[1]=*v;
            memset(v,0,sizeof(*v));
            if(l->kind){
                w->seed=w->seed*1664525u+1013904223u;
                v->seed=w->seed?w->seed:1;
                v->spec=*l;
                v->force=l->v[W_INTENSITY]*.01;
                v->cycle=wf_rand(v);
                wf_trigger(v);
                // Do not lose the first short cue in a multi-second fade-in.
                if(world_event(l->kind))v->age=-.15-.85*wf_rand(v)-.075*l->v[W_FADE_IN];
            }
        }
        v->spec=*l;
        if(l->kind || v[1].spec.kind)w->count=i+1;
    }
}
// Post-render only. Exports never contain narration or the voice gate.
static void wf_duck(float *stereo,unsigned frames,double *gain,int percent,int speaking){
    double target=speaking?1-percent*.01:1;
    double rate=target<*gain?.00065:.000045;
    if(target==1 && *gain==1)return;
    for(unsigned i=0;i<frames;i++){
        *gain+=(target-*gain)*rate;
        if(fabs(target-*gain)<.000001)*gain=target;
        *stereo++*=(float)*gain;
        *stereo++*=(float)*gain;
    }
}
static void wf_render(WorldState *w,const WorldMix *mix,double *pair){
    if(!w->count && !w->tail)return;
    double wet[2]={0};
    for(unsigned i=0;i<w->count;i++)for(unsigned side=0;side<2;side++){
        WorldVoice *v=&w->voice[i][side];
        int k=v->spec.kind;
        if(!k)continue;
        const int *s=v->spec.v;
        int bus=world_event(k)?mix->effects:mix->atmos;
        double goal=side?0:s[W_LEVEL]*bus*.0001;
        if(goal!=v->goal){
            double fade=goal && v->gain?.04:.02+.1*s[goal>v->gain?W_FADE_IN:W_FADE_OUT];
            v->goal=goal;v->step=(goal-v->gain)/(SC_RATE*fade);
        }
        if(fabs(goal-v->gain)<=fabs(v->step))v->gain=goal;
        else v->gain+=v->step;
        if(!v->gain){if(side)v->spec.kind=0;continue;}
        v->force+=.001*(s[W_INTENSITY]*.01-v->force);
        double x=wf_sound(v);
        double distance=s[W_DISTANCE]*.01,cut=1-.94*distance;
        v->filter+=cut*cut*(x-v->filter);
        v->pan+=.001*(fmax(-1,fmin(1,s[W_PAN]*.01+v->move))-v->pan);
        double sample=3.45*wf_trim(k)*v->filter*v->gain/(1+3.0*distance);
        for(int ch=0;ch<2;ch++){
            double channel=sample*sqrt(.5+(ch?.5:-.5)*v->pan);
            pair[ch]+=channel;
            wet[ch]+=channel*s[W_REVERB]*.01;
        }
    }
    if(wet[0] || wet[1])w->tail=3*SC_RATE;
    if(w->tail){
        sc_room(&w->room,wet,pair,1.0);
        if(!--w->tail)memset(&w->room,0,sizeof(w->room));
    }
}
