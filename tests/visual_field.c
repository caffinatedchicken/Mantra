// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/visual_field.h"
#include <assert.h>
#include <stdio.h>
static uint32_t pixels[FIELD_SIZE], baseline[FIELD_SIZE];
static void reset(void){memset(field,0,sizeof(field));field_spin=field_time=0;}
int main(int argc,char **argv){
    for(int scene=0;scene<FIELD_SCENES;scene++){
        FieldInput input={.scene=scene,.aspect=1.6f};
        reset();field_render(&input,baseline);
        reset();input.bands[1]=.7f;input.bands[7]=.6f;input.bands[20]=.4f;
        field_render(&input,pixels);
        assert(memcmp(pixels,baseline,sizeof(pixels)));
        memcpy(baseline,pixels,sizeof(pixels));
        for(int i=0;i<16;i++)field_render(&input,pixels);
        assert(memcmp(pixels,baseline,sizeof(pixels)));
        unsigned bright=0;
        for(int i=0;i<FIELD_SIZE;i++){
            assert(!(pixels[i]&0xff000000));
            bright+=((pixels[i]&255)>104 || ((pixels[i]>>8)&255)>104 || (pixels[i]>>16)>104);
        }
        assert(bright>1500 && bright<FIELD_SIZE/2);
        if(argc>1){
            char name[256];snprintf(name,sizeof(name),"%s/%d.bgrx",argv[1],scene);
            FILE *out=fopen(name,"wb");assert(out);fwrite(pixels,1,sizeof(pixels),out);fclose(out);
        }
        input.aspect=.3f;field_render(&input,pixels);
        input.aspect=4.f;field_render(&input,pixels);
    }
    puts("PASS isolated visual scenes, audio response, movement and aspect ratios");
}
