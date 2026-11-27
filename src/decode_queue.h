/* SPDX-License-Identifier: GPL-3.0-or-later */
/* One producer, one consumer. The render thread only copies prepared PCM. */
#include "rate.h"
enum { QUEUE_BLOCKS = 8 };
typedef struct {
    drflac *decoder;
    HalfRate rate;
    UINT32 frames;
    unsigned width;
    HANDLE stop, free_slots, ready_slots, primed;
    BYTE *blocks;
    int32_t *scratch;
    size_t block_size;
    UINT32 used[QUEUE_BLOCKS];
} DecodeQueue;

static DWORD WINAPI decode_ahead(void *argument) {
    DecodeQueue *q=argument;
    HANDLE waits[]={q->stop,q->free_slots};
    unsigned index=0, produced=0;
    while (WaitForMultipleObjects(2,waits,FALSE,INFINITE)==WAIT_OBJECT_0+1) {
        unsigned count=q->rate.filter ? read_half_rate(&q->rate,q->decoder,q->frames,q->scratch) : (unsigned)drflac_read_pcm_frames_s32(q->decoder,q->frames,q->scratch);
        size_t sample_count=(size_t)count*q->decoder->channels;
        BYTE *block=q->blocks+index*q->block_size;
        pack_pcm(block,q->scratch,sample_count,q->width);
        memset(block+sample_count*q->width,0,q->block_size-sample_count*q->width);
        q->used[index]=count;
        ReleaseSemaphore(q->ready_slots,1,NULL);
        if (++produced==QUEUE_BLOCKS || count==0) SetEvent(q->primed);
        if (count==0) break;
        index=(index+1)%QUEUE_BLOCKS;
    }
    return 0;
}

