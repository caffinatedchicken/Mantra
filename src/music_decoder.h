// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdlib.h>
#include <stdint.h>
#include "../third_party/dr_mp3.h"

typedef struct {
    void *source;
    int (*source_alive)(void*);
    void (*close_source)(void*);
    drflac *flac;
    drmp3 *mp3;
    unsigned sampleRate, channels, bitsPerSample;
    uint64_t totalPCMFrameCount;
} MusicDecoder;

static MusicDecoder *wrap_flac(drflac *flac) {
    if (!flac) return NULL;
    MusicDecoder *d=calloc(1,sizeof(*d));
    if (!d) {drflac_close(flac);return NULL;}
    d->flac=flac;
    d->sampleRate=flac->sampleRate;d->channels=flac->channels;
    d->bitsPerSample=flac->bitsPerSample;d->totalPCMFrameCount=flac->totalPCMFrameCount;
    return d;
}

static void describe_mp3(MusicDecoder *d){
    d->channels=d->mp3->channels;d->sampleRate=d->mp3->sampleRate;
    d->bitsPerSample=16; /* decoder output precision */
    if (d->mp3->totalPCMFrameCount!=DRMP3_UINT64_MAX)
        d->totalPCMFrameCount=drmp3_get_pcm_frame_count(d->mp3);
}

static MusicDecoder *open_mp3(drmp3_read_proc read,drmp3_seek_proc seek,void *stream) {
    MusicDecoder *d=calloc(1,sizeof(*d));
    if (!d) return NULL;
    d->mp3=calloc(1,sizeof(*d->mp3));
    if (!d->mp3 || !drmp3_init(d->mp3,read,seek,NULL,NULL,stream,NULL)) {
        free(d->mp3);free(d);return NULL;
    }
    describe_mp3(d);
    return d;
}

static unsigned music_read(MusicDecoder *d,unsigned frames,void *out,int floating) {
    if (d->source_alive && !d->source_alive(d->source))return 0;
    if (d->flac) return floating ? drflac_read_pcm_frames_f32(d->flac,frames,out)
                                : drflac_read_pcm_frames_s32(d->flac,frames,out);
    if (floating) return drmp3_read_pcm_frames_f32(d->mp3,frames,out);
    drmp3_int16 samples[1024*2];
    unsigned count=0;
    while (count<frames) {
        unsigned n=frames-count;
        if(n>1024)n=1024;
        unsigned got=(unsigned)drmp3_read_pcm_frames_s16(d->mp3,n,samples);
        for(unsigned i=0;i<got*d->channels;++i)
            ((int32_t*)out)[count*d->channels+i]=(int32_t)samples[i]*65536;
        count+=got;
        if(got<n)break;
    }
    return count;
}
static int music_seek(MusicDecoder *d,uint64_t frame) {
    return d->flac ? drflac_seek_to_pcm_frame(d->flac,frame) : drmp3_seek_to_pcm_frame(d->mp3,frame);
}
static void music_close(MusicDecoder *d) {
    if (!d) return;
    if (d->flac) drflac_close(d->flac);
    if (d->mp3) {drmp3_uninit(d->mp3);free(d->mp3);}
    if(d->close_source)d->close_source(d->source);
    free(d);
}
