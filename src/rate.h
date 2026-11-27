/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "../third_party/speex/speex_resampler.h"
#include <stdint.h>
#include <math.h>
enum { RATE_CHUNK = 512 };
typedef struct {
    SpeexResamplerState *filter;
    float input[RATE_CHUNK*2], output[RATE_CHUNK*2];
    unsigned position, available, valid;
    uint64_t start_frame, input_frames, output_frames;
    int eof, failed;
} HalfRate;

/* dr_flac float samples are normalized. The producer eventually packs the
   signed, left-aligned values into the driver-selected PCM container. */
typedef unsigned (*ReadFloatFrames)(void *source,unsigned frames,float *dst);
static unsigned read_half_rate(HalfRate *r, unsigned channels, ReadFloatFrames read_frames,
                               void *source,unsigned requested, int32_t *dst) {
    unsigned written=0;
    while (written<requested) {
        if (r->position==r->available) {
            r->position=0;
            r->available=read_frames(source,RATE_CHUNK,r->input);
            r->input_frames+=r->available;
            if (!r->available) {
                r->eof=1;
                memset(r->input,0,sizeof(r->input));
                r->available=RATE_CHUNK;
            }
        }
        unsigned capacity=requested-written;
        if (capacity>RATE_CHUNK) capacity=RATE_CHUNK;
        if (r->eof) {
            uint64_t left=(r->input_frames+1)/2-r->output_frames;
            if (capacity>left) capacity=(unsigned)left;
            if (!capacity) break;
        }
        spx_uint32_t consumed=r->available-r->position, produced=capacity;
        int rc=speex_resampler_process_interleaved_float(r->filter,r->input+r->position*channels,&consumed,r->output,&produced);
        if (rc!=RESAMPLER_ERR_SUCCESS || (!consumed && !produced)) {r->failed=1;break;}
        for (unsigned i=0;i<produced*channels;i++) {
            double sample=(double)r->output[i]*2147483648.0;
            int32_t v=sample>=INT32_MAX ? INT32_MAX : sample<=INT32_MIN ? INT32_MIN : (int32_t)llround(sample);
            dst[written*channels+i]=(int32_t)((uint32_t)v & (UINT32_MAX << (32-r->valid)));
        }
        written+=produced;
        r->position+=consumed;
        r->output_frames+=produced;
    }
    return written;
}
