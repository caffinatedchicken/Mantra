/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "../src/scene_render.h"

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
static void check_grove(void){
    // A mix saved by the first preview, including its original noise colour.
    int old[]={38,35,10,30,200,600,20,15,5,13,SC_BROWN};
    SceneMix mix;
    assert(scene_decode(&mix,old,sizeof(old)));
    assert(mix.colour==SC_BROWN && mix.program==SC_STEADY && mix.value[SC_HALL]==13);
    assert(!mix.value[SC_BIRDS] && !mix.value[SC_SCRATCH] && mix.value[SC_ACTIVITY]==50);
    old[10]=8;
    assert(!scene_decode(&mix,old,sizeof(old)));
    assert(!scene_decode(&mix,old,sizeof(old)-1));
    assert(scene_decode(&mix,&sacred_grove,sizeof(mix)));
    assert(!memcmp(&mix,&sacred_grove,sizeof(mix)));
    mix.program=SC_PROGRAMS;
    assert(!scene_valid(&mix));
    mix=sacred_grove;
    mix.program=SC_PREVIEW;
    for(int sec=0;sec<=90;sec++){
        double full[SC_COUNT],fast[SC_COUNT];
        sc_targets(&sacred_grove,(uint64_t)sec*30*SC_RATE,full);
        sc_targets(&mix,sec*SC_RATE,fast);
        for(int i=0;i<SC_COUNT;i++){
            assert(full[i]==fast[i] && fast[i]>=0 && fast[i]<=mix.value[i]);
        }
        if(sec==0)assert(fast[SC_BIRDS]>0 && !fast[SC_RAIN] && !fast[SC_NOISE]);
        if(sec==40)assert(!fast[SC_BIRDS] && fast[SC_THUNDER]>0 && fast[SC_RAIN]>0);
        if(sec==70)assert(fast[SC_GLASS]>0 && fast[SC_NOISE]>0 && fast[SC_SCRATCH]>0);
        if(sec==90)assert(!fast[SC_MASTER]);
    }
    sc_init(&a,&mix,590);sc_init(&b,&mix,590);
    for(int sec=0;sec<90;sec++){
        double rms=render_second(&mix);
        assert(rms>0);
        if(sec==89)assert(rms<.001);
        sc_render(&b,&mix,copy,1237);
        sc_render(&b,&mix,copy+2474,SC_RATE-1237);
        assert(!memcmp(samples,copy,sizeof(samples)));
    }
    assert(render_second(&mix)==0);
    sc_restart(&a,&mix);
    assert(render_second(&mix)>0);
    mix.value[SC_MASTER]=0;
    render_second(&mix);
    assert(render_second(&mix)==0 && a.elapsed==3*SC_RATE);
    // Each new sound is independently audible with all other channels muted.
    for(int layer=SC_WIND;layer<=SC_SCRATCH;layer++){
        mix=at_anchor;
        mix.value[SC_OCEAN]=mix.value[SC_TONE]=mix.value[SC_NOISE]=0;
        mix.value[layer]=60;
        sc_init(&a,&mix,43);
        double total=0;
        for(int i=0;i<6;i++)total+=render_second(&mix);
        assert(total>.001);
    }
    puts("PASS Sacred Grove automation, stereo layers, preview parity, end fade, restart and legacy mixes");
}
static void check_clips(void){
    assert(clip_seconds(L"00:12:35")==755 && clip_seconds(L"14:20")==860 && clip_seconds(L"9")==9);
    assert(clip_seconds(L"1:60")==-1 && clip_seconds(L"-1")==-1 && clip_seconds(L"")==-1);
    assert(clip_seconds(L"23:59:59")==86399 && clip_seconds(L"00:00:01.5")==-1);
    assert(clip_name_valid(L"Regn på ruden") && !clip_name_valid(L"..\\x") && !clip_name_valid(L"nav://foo"));
    int previous[17]={46,0,22,0,200,600,35,25,0,0,58,27,42,37,42,SC_BROWN,SC_GROVE};
    SceneMix mix;
    assert(scene_decode(&mix,previous,sizeof(previous)) && mix.program==SC_GROVE && !mix.clip[0]);
    wcscpy(mix.clip,L"Rain");
    SceneMix saved;
    assert(scene_decode(&saved,&mix,sizeof(mix)) && !wcscmp(saved.clip,L"Rain"));
    wcscpy(mix.clip,L"../x");
    assert(!scene_decode(&saved,&mix,sizeof(mix)));
    int16_t pcm[16]={800,-800,1000,-1000,1200,-1200,1400,-1400,1600,-1600,1800,-1800,2000,-2000,2200,-2200};
    SceneClip clip={pcm,8};
    double frame[2];
    SceneClipCursor c={0};
    for(int i=0;i<8;i++){
        clip_next(&c,&clip,2,frame);
        assert(frame[0]==-frame[1]);
    }
    assert(c.pos==2 && frame[0]*32768==1600);
    for(int i=0;i<1024;i++){
        clip_next(&c,&clip,i%31,frame);
        assert(c.pos<8 && c.overlap<=4 && frame[0]>0 && frame[1]<0);
    }
    mix=at_anchor;
    mix.value[SC_OCEAN]=mix.value[SC_NOISE]=mix.value[SC_TONE]=0;
    sc_init(&a,&mix,12);sc_init(&b,&mix,12);
    a.clip=b.clip=clip;
    assert(render_second(&mix)>.001);
    sc_render(&b,&mix,copy,493);
    sc_render(&b,&mix,copy+986,SC_RATE-493);
    assert(!memcmp(samples,copy,sizeof(samples)));
    mix.value[SC_CLIP]=0;render_second(&mix);
    assert(render_second(&mix)==0);
    mix.value[SC_CLIP]=100;
    mix.program=SC_PREVIEW;
    sc_restart(&a,&mix);a.elapsed=90*SC_RATE-100;
    render_second(&mix);
    assert(samples[200]==0 && render_second(&mix)==0);
    puts("PASS Clip intervals, legacy presets, stereo loop crossover, level mute and timeline completion");
}
static void check_export(void){
    assert(sc_export_valid(1,0,60) && sc_export_valid(180,10800,0));
    assert(!sc_export_valid(0,0,0) && !sc_export_valid(181,0,0));
    assert(!sc_export_valid(1,31,30) && !sc_export_valid(10,-1,0));
    static unsigned char pcm[SC_RATE*SC_BYTES];
    SceneMix mix=at_anchor;
    sc_init(&a,&mix,322);
    int16_t clip[]={12345,-800,2350,-12000,100,900};
    a.clip=(SceneClip){clip,3};
    for(int i=0;i<4;i++)render_second(&mix);
    b=a;
    sc_prepare_export(&b,&mix,1,SC_RATE);
    render_second(&mix);
    sc_pcm24(&b,&mix,0,0,copy,pcm,SC_RATE);
    assert(!memcmp(samples,copy,sizeof(samples)));
    for(unsigned i=0;i<2*SC_RATE;i++){
        uint32_t v=(uint32_t)lround(samples[i]*8388608.0);
        assert(pcm[i*3]==(v&255) && pcm[i*3+1]==((v>>8)&255) && pcm[i*3+2]==((v>>16)&255));
    }
    mix=sacred_grove;mix.program=SC_PREVIEW;
    sc_init(&a,&mix,66);
    sc_prepare_export(&a,&mix,0,SC_RATE);
    sc_pcm24(&a,&mix,12000,24000,samples,pcm,24000);
    assert(a.target[SC_RAIN]>0 && a.target[SC_THUNDER]>0);
    sc_pcm24(&a,&mix,12000,24000,samples,pcm+24000*SC_BYTES,24000);
    assert(a.target[SC_MASTER]==mix.value[SC_MASTER]);
    for(int i=0;i<SC_BYTES;i++)assert(!pcm[i] && !pcm[sizeof(pcm)-1-i]);
    sc_init(&a,&mix,66);
    a.elapsed=45*SC_RATE;
    sc_prepare_export(&a,&mix,1,180*SC_RATE);
    a.elapsed=100*SC_RATE;
    assert(render_second(&mix)>0 && a.target[SC_THUNDER]>0 && a.target[SC_BIRDS]==0);
    puts("PASS Soundscapes export snapshot, clip, stereo PCM24, fade endpoints and timeline modes");
}
static void check_abbey(void){
    SceneClipMixV1 legacy={{55,65,48,30,200,600,0,0,0,0,0,0,0,0,50,35,10},SC_PINK,SC_STEADY,L"Rain"};
    SceneMix m;
    assert(scene_decode(&m,&legacy,sizeof(legacy)) && !wcscmp(m.clip,L"Rain"));
    for(int i=SC_MONK;i<SC_COUNT;i++)assert(!m.value[i]);
    m.value[SC_AIR]=-13;assert(!scene_valid(&m));
    m.value[SC_AIR]=13;assert(!scene_valid(&m));
    for(int i=SC_MONK;i<=SC_MUSIC;i++){
        m=sunken_abbey;
        for(int j=SC_MONK;j<=SC_ECHO;j++)if(j!=i)m.value[j]=0;
        sc_init(&a,&m,11);
        for(int j=0;j<4;j++)render_second(&m);
        assert(render_second(&m)>.003);
        if(i==SC_DEEP)for(int j=0;j<SC_RATE;j++)assert(samples[2*j]==samples[2*j+1]);
    }
    m=sunken_abbey;
    m.value[SC_SUB]=4;m.value[SC_BASS]=6;m.value[SC_AIR]=-3;
    sc_init(&a,&m,1);
    assert(eq_response_db(&a.eq.current,62.5,SC_RATE)>5.9);
    assert(eq_response_db(&a.eq.current,16000,SC_RATE)<-2.9);
    b=a;
    for(int j=0;j<21;j++){
        assert(render_second(&m)>.002);
        sc_render(&b,&m,copy,1237);
        sc_render(&b,&m,copy+2474,SC_RATE-1237);
        assert(!memcmp(samples,copy,sizeof(samples)));
    }
    assert(a.abbey.step==3);
    static unsigned char pcm[SC_RATE*SC_BYTES];
    sc_prepare_export(&b,&m,1,SC_RATE);
    render_second(&m);
    sc_pcm24(&b,&m,0,0,copy,pcm,SC_RATE);
    assert(!memcmp(samples,copy,sizeof(samples)));
    // A flat EQ after the edit ramp must match a renderer that never used it.
    b=a;
    for(int i=SC_SUB;i<SC_COUNT;i++)m.value[i]=0;
    sc_eq_target(&b.eq,&m,1);
    render_second(&m);sc_render(&b,&m,copy,SC_RATE);
    assert(!a.eq.remaining && !memcmp(samples+SC_BLEND*2,copy+SC_BLEND*2,sizeof(samples)-SC_BLEND*2*sizeof(float)));
    // Verify a discrete echo and a sustained, decaying room tail.
    for(int fx=SC_ROOM;fx<=SC_ECHO;fx++){
        memset(&a.space,0,sizeof(a.space));
        double levels[SC_COUNT]={0},early=0,late=0;
        levels[fx]=100;
        for(int i=0;i<5*SC_RATE;i++){
            double send[2]={i==0?1.:0.,0},pair[2]={0};
            sc_space(&a.space,levels,send,pair);
            if(fx==SC_ECHO && i==44496)assert(pair[1]>.1);
            double power=pair[0]*pair[0]+pair[1]*pair[1];
            if(i<SC_RATE)early+=power;
            if(i>=4*SC_RATE)late+=power;
        }
        assert(early>late && late>0);
    }
    puts("PASS Abbey layers, preset migration, EQ boost, bypass, room tail, echo and FLAC parity");
}
static void check_chant(void){
    // Load the preceding binary preset including its local clip and EQ.
    SceneMix m=sunken_abbey,loaded;
    m.value[SC_SUB]=4;wcscpy(m.clip,L"Fugle");
    assert(scene_decode(&loaded,&m,offsetof(SceneMix,chant)));
    assert(loaded.value[SC_SUB]==4 && !wcscmp(loaded.clip,m.clip) && !loaded.chant.mode);
    m=chakra_meditation;
    assert(scene_valid(&m) && chant_length(&m.chant)==7);
    for(int i=0;i<CH_SLIDERS;i++){
        m.chant.value[i]=chant_min[i]-1;assert(!scene_valid(&m));
        m.chant.value[i]=chant_max[i]+1;assert(!scene_valid(&m));
        m=chakra_meditation;
    }
    m.chant.repeats=6;assert(!scene_decode(&loaded,&m,sizeof(m)));
    m.chant.repeats=5;
    assert(chant_length(&m.chant)==756 && chant_sound(&m.chant,107)==CH_LAM);
    assert(chant_sound(&m.chant,108)==CH_VAM && chant_sound(&m.chant,755)==CH_OM);
    m.chant.crown=1;assert(chant_sound(&m.chant,755)==CH_AH);
    m.chant.crown=2;assert(chant_sound(&m.chant,755)==CH_OFF);

    // Every syllable has its own onset. Compare in isolation, using
    // identical seeds, with no bowl, ambience or room reflections.
    m=chakra_meditation;
    m.value[SC_DEEP]=m.value[SC_MUSIC]=m.value[SC_ROOM]=m.chant.bowls=0;
    m.chant.loop=0;m.chant.value[CH_SECONDS]=3;
    static float attacks[7][4800];
    for(int mode=CH_LAM;mode<=CH_AH;mode++){
        m.chant.mode=mode;sc_init(&a,&m,14);
        render_second(&m);assert(render_second(&m)>.001);
        memcpy(attacks[mode-CH_LAM],samples+2*28800,sizeof(attacks[0]));
        for(int i=CH_LAM;i<mode;i++)assert(memcmp(attacks[mode-CH_LAM],attacks[i-CH_LAM],sizeof(attacks[0])));
        assert(render_second(&m)>.003);
        render_second(&m);render_second(&m);
        assert(a.chant.slot==1 && render_second(&m)==0);
    }
    m.chant.mode=CH_ALL;m.chant.crown=2;m.chant.loop=1;
    sc_init(&a,&m,14);
    for(int slot=0;slot<7;slot++){
        assert(a.chant.slot==slot);
        double total=0;
        for(int sec=0;sec<5;sec++)total+=render_second(&m);
        assert(slot==6?total==0:total>.01);
    }
    assert(!a.chant.slot);
    m=chakra_meditation;m.chant.voice=CH_GROUP;
    sc_init(&a,&m,375);
    for(int i=0;i<7;i++)render_second(&m);
    b=a;sc_prepare_export(&b,&m,1,3*SC_RATE);
    for(int i=0;i<3;i++){
        render_second(&m);
        sc_render(&b,&m,copy,789);sc_render(&b,&m,copy+1578,SC_RATE-789);
        assert(!memcmp(samples,copy,sizeof(samples)));
    }
    assert(a.chant.slot==1 && b.chant.slot==1);
    m.chant.voice=CH_HIGH;m.chant.mode=CH_OM;
    render_second(&m);
    assert(a.chant.slot==0 && a.elapsed==11*SC_RATE && a.chant.options.voice==CH_HIGH);
    m.chant.mode=CH_OFF;render_second(&m);assert(!a.chant.options.mode);
    puts("PASS Mantra voices, syllable attacks, chakra order, ending, loops, preset migration and live export");
}
int main(void){
    check_chant();
    check_abbey();
    check_export();
    check_clips();
    check_grove();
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
