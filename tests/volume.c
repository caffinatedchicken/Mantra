#include <assert.h>
#include "../src/volume.h"
int main(void){
    for(unsigned width=2;width<=4;width++)for(unsigned bits=16;bits<=width*8;bits+=8){
        int64_t limit=(int64_t)1<<(bits-1);
        int64_t v[]={-limit,-1,0,1,limit-1};
        for(unsigned i=0;i<5;i++)for(int gain=0;gain<=100;gain++){
            unsigned shift=width*8-bits;
            uint32_t raw=(uint32_t)v[i]<<shift;
            uint32_t expected=(uint32_t)(v[i]*gain/100)<<shift;
            uint8_t data[5]={0,0,0,0,0};
            for(unsigned b=0;b<width;b++)data[b]=(uint8_t)(raw>>(8*b));
            data[width]=0xa5;
            attenuate_pcm(data,1,width,bits,gain);
            for(unsigned b=0;b<width;b++)assert(data[b]==(uint8_t)(expected>>(8*b)));
            assert(data[width]==0xa5);
        }
    }
}
