/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../src/scene_render.h"
#include "../src/world_rules.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

static ScSynth a,b;
static float samples[2*SC_RATE],copy[2*SC_RATE];
static unsigned char pcm[6*SC_RATE],other[6*SC_RATE];
static SceneMix blank(void){
    SceneMix mix=at_anchor;
    mix.value[SC_OCEAN]=mix.value[SC_TONE]=mix.value[SC_NOISE]=0;
    return mix;
}
// Render actual presets through the live path. First differences weight
// broadband hiss more than low notes. They catch a noisy bed even if its
// volume is turned down. Exclude the startup ramp from the RMS window.
static void check_balance(void){
    for(int id=0;id<WP_COUNT;id++){
        SceneMix mix=blank();
        world_profile(&mix.world,id,100);
        sc_init(&a,&mix,590012);
        double energy=0,brightness=0;
        for(int second=0;second<10;second++){
            sc_render(&a,&mix,samples,SC_RATE);
            if(second<3)continue;
            for(unsigned i=0;i<2*SC_RATE;i++){
                double x=samples[i],d=i>=2?x-samples[i-2]:0;
                energy+=x*x;
                brightness+=d*d;
                assert(fabs(x)<.35);
            }
        }
        if(id==WP_SILENCE){assert(energy==0);continue;}
        double rms=sqrt(energy/(14*SC_RATE));
        assert(rms>.010 && rms<.040);
        assert(brightness<.025*energy);
    }
    SceneMix mix=blank();
    world_profile(&mix.world,WP_FOREST,100);
    mix.world.atmos=0; // Hear only the first bird call.
    sc_init(&a,&mix,590012);
    double peak=0;
    for(int second=0;second<4;second++){
        sc_render(&a,&mix,samples,SC_RATE);
        for(unsigned i=0;i<2*SC_RATE;i++){
            if(second<2)assert(samples[i]==0);
            peak=fmax(peak,fabs(samples[i]));
        }
    }
    assert(peak>.008 && peak<.15);
    puts("PASS World Forge preset balance, background brightness, first cue and silence");
}
// A single long, rising tone made the stream whistle even when RMS and
// brightness were in range. Count strongly periodic 20 ms windows at a
// 1.5 ms lag, near the middle of the old oscillator's pitch range.
static void check_river(void){
    SceneMix mix=blank();
    world_profile(&mix.world,WP_RIVER,100);
    assert(mix.world.layer[0].kind==W_RIVER && mix.world.layer[1].kind==W_RIVER);
    for(int i=2;i<WF_SLOTS;i++)assert(!mix.world.layer[i].kind);
    sc_init(&a,&mix,590012);
    enum { window=SC_RATE/50, lag=SC_RATE*3/2000 };
    unsigned tonal=0,total=0;
    double left=0,right=0,cross=0;
    for(int second=0;second<10;second++){
        sc_render(&a,&mix,samples,SC_RATE);
        if(second<3)continue;
        for(int i=0;i<SC_RATE;i++){
            double l=samples[2*i],r=samples[2*i+1];
            left+=l*l;right+=r*r;cross+=l*r;
        }
        for(int start=0;start+window<=SC_RATE;start+=window){
            double xx=0,yy=0,xy=0;
            for(int i=start;i<start+window-lag;i++){
                double x=samples[2*i],y=samples[2*(i+lag)];
                xx+=x*x;yy+=y*y;xy+=x*y;
            }
            assert(xx>0 && yy>0);
            if(fabs(xy)>.55*sqrt(xx*yy))tonal++;
            total++;
        }
    }
    assert(tonal*20<total);
    // Both banks must be audible, with shared sound but distinct detail.
    double correlation=cross/sqrt(left*right);
    assert(left>.8*right && right>.8*left);
    assert(correlation>.55 && correlation<.85);
    b=a;
    sc_render(&a,&mix,samples,SC_RATE);
    sc_render(&b,&mix,copy,821);sc_render(&b,&mix,copy+1642,SC_RATE-821);
    assert(!memcmp(samples,copy,sizeof(copy)));
    puts("PASS River resonance, stereo balance and continuity");
}
int main(void){
    check_balance();
    check_river();
    WorldRules r;
    assert(wf_parse(&r,world_defaults,0));
    WorldMatch m=wf_match(&r,L"The Haunted Forest");
    assert(m.first==WP_FOREST && m.second==WP_HORROR && m.weight==90 && m.blend==62);
    assert(wf_match(&r,L"Chapter 89").first<0 && wf_match(&r,L"Haunted").first<0);
    assert(wf_match(&r,L"Forestry").first<0 && wf_match(&r,L"Forest or Tavern").first<0);
    assert(wf_match(&r,L"THE TAVERN").first==WP_TAVERN);
    assert(wf_match(&r,L"Chapter 7—The Forest").first==WP_FOREST);
    assert(wf_match(&r,L"Memories of the tavern").first<0);
    assert(wf_match(&r,L"On the way to the crypt").first<0);
    assert(wf_match(&r,L"The Mountain Pass").first==WP_PASS);
    assert(wf_match(&r,L"The Long Walk").first==WP_WALK);
    assert(wf_match(&r,L"The Forgotten Crypt").first==WP_CRYPT);
    assert(wf_match(&r,L"Across the Ocean").first==WP_OCEAN);
    assert(wf_match(&r,L"Den hjemsøgte skov").first==WP_FOREST);
    assert(!wf_parse(&r,L"x=Unknown",0) && !wf_parse(&r,L"x=Forest,101",0));
    assert(!wf_parse(&r,L"00:02:60=Forest",1) && !wf_parse(&r,L"00:02:00=Ocean\n00:01:00=Forest",1));
    assert(wf_parse(&r,L"00:00:02=Forest,80\r\n00:35:01=Supermarket\n01:00:00=Silence",1));
    assert(wf_time(&r,1999).first<0 && wf_time(&r,2101000).first==WP_STORE);
    assert(wf_time(&r,3610000).first==WP_SILENCE && wf_time(&r,2100999).first==WP_FOREST);
    SceneMix mix=blank(),loaded;
    assert(scene_decode(&loaded,&mix,offsetof(SceneMix,world)) && !loaded.world.enabled);
    for(int k=1;k<W_SOUNDS;k++){
        mix=blank();
        assert(world_add(&mix.world,k,85,0)==0);
        mix.world.layer[0].v[W_FADE_IN]=0;
        sc_init(&a,&mix,57);a.frame=SC_RATE*4;
        double energy=0;
        for(int i=0;i<2;i++){
            sc_render(&a,&mix,samples,SC_RATE);
            for(unsigned j=0;j<2*SC_RATE;j++){
                assert(isfinite(samples[j]) && fabs(samples[j])<=.901);
                energy+=samples[j]*samples[j];
            }
        }
        assert(energy>.001);
    }
    mix=blank();
    for(int i=0;i<WF_SLOTS;i++)assert(world_add(&mix.world,W_FIRE,85,i%2?70:-70)==i);
    assert(world_add(&mix.world,W_CART,80,0)<0);
    assert(scene_decode(&loaded,&mix,sizeof(mix)) && !memcmp(&loaded,&mix,sizeof(mix)));
    loaded.world.layer[6].kind=W_SOUNDS;assert(!scene_valid(&loaded));
    loaded=mix;loaded.world.layer[0].v[W_PAN]=-101;assert(!scene_valid(&loaded));
    sc_init(&a,&mix,111);b=a;
    clock_t start=clock();
    sc_render(&a,&mix,samples,SC_RATE);
    double seconds=(double)(clock()-start)/CLOCKS_PER_SEC;
    sc_render(&b,&mix,copy,821);sc_render(&b,&mix,copy+1642,SC_RATE-821);
    assert(!memcmp(samples,copy,sizeof(copy)));
    assert(a.world.voice[0][0].seed!=a.world.voice[1][0].seed);
    memset(&mix.world.layer,0,sizeof(mix.world.layer));
    world_profile(&mix.world,WP_STORE,100);
    sc_render(&a,&mix,samples,SC_RATE);
    assert(a.world.voice[0][1].gain>0 && a.world.voice[0][0].gain>0);
    b=a;
    sc_prepare_export(&a,&mix,1,SC_RATE);
    sc_prepare_export(&b,&mix,1,SC_RATE);
    sc_pcm24(&a,&mix,0,0,samples,pcm,SC_RATE);
    sc_pcm24(&b,&mix,0,0,copy,other,SC_RATE);
    assert(!memcmp(pcm,other,sizeof(pcm)) && memcmp(pcm,pcm+6,600));
    double gain=1;
    wf_duck(samples,SC_RATE,&gain,60,1);assert(fabs(gain-.4)<.001);
    wf_duck(samples,SC_RATE,&gain,60,0);assert(gain>.9 && gain<=1);
    printf("PASS %d World Forge sounds, 12 layers, fades, independent seeds, legacy mixes, chapter blends, source timeline, ducking, FLAC PCM. One second at 12 layers %.3f CPU s\n",W_SOUNDS-1,seconds);
}
