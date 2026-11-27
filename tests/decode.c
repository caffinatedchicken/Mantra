/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include "../src/pcm.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_SIMD
#include "../third_party/dr_flac.h"

int main(int argc,char **argv) {
    if(argc!=3) return 2;
    drflac *f=drflac_open_file(argv[1],NULL);
    if(!f) return 3;
    unsigned width=(unsigned)atoi(argv[2]);
    if(width<2 || width>4 || width*8 < f->bitsPerSample || f->channels>2) return 4;
    int32_t samples[2*73];
    uint8_t packed[sizeof(samples)];
    unsigned got;
    while((got=(unsigned)drflac_read_pcm_frames_s32(f,73,samples))) {
        size_t n=got*f->channels;
        pack_pcm(packed,samples,n,width);
        if(fwrite(packed,width,n,stdout)!=n) return 5;
    }
    drflac_close(f);
    return 0;
}
