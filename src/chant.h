/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
enum { CH_OFF,CH_ALL,CH_LAM,CH_VAM,CH_RAM,CH_YAM,CH_HAM,CH_OM,CH_AH,CH_MODES };
enum { CH_LEVEL,CH_PITCH,CH_SECONDS,CH_TAIL,CH_RESONANCE,CH_SLIDERS };
enum { CH_DEEP,CH_HIGH,CH_GROUP };
static const int chant_min[]={0,72,3,15,0},chant_max[]={100,160,14,75,100};
static const int chant_reps[]={1,3,9,27,54,108};
typedef struct {
    int value[CH_SLIDERS];
    int mode,voice,repeats,crown,bowls,loop;
} ChantOptions;
#define CHANT_DEFAULT(mode) {{58,108,6,40,58},mode,CH_DEEP,0,0,1,1}
static int chant_valid(const ChantOptions *c){
    for(int i=0;i<CH_SLIDERS;i++)
        if(c->value[i]<chant_min[i] || c->value[i]>chant_max[i])return 0;
    return (unsigned)c->mode<CH_MODES && (unsigned)c->voice<=CH_GROUP &&
           (unsigned)c->repeats<sizeof(chant_reps)/sizeof(int) && (unsigned)c->crown<3 &&
           (unsigned)c->bowls<=1 && (unsigned)c->loop<=1;
}
static int chant_length(const ChantOptions *c){
    return chant_reps[c->repeats]*(c->mode==CH_ALL?7:1);
}
static int chant_sound(const ChantOptions *c,int slot){
    if(c->mode!=CH_ALL)return c->mode;
    int section=slot/chant_reps[c->repeats];
    if(section==6)return c->crown==2?CH_OFF:c->crown?CH_AH:CH_OM;
    return CH_LAM+section;
}
