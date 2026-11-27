/* SPDX-License-Identifier: GPL-3.0-or-later */
/* One producer, one consumer. The render thread only copies prepared PCM. */
#include "rate.h"
enum { QUEUE_BLOCKS = 8 };
typedef struct {
    drflac *decoder;
    drflac *owned;
    drflac *(*open_next)(void *, unsigned);
    void *playlist;
    unsigned track, block_track[QUEUE_BLOCKS];
    drflac_uint64 track_frames, end_frame[QUEUE_BLOCKS], total[QUEUE_BLOCKS];
    int finished, incomplete;
    HalfRate rate;
    UINT32 frames;
    unsigned width;
    HANDLE stop, free_slots, ready_slots, primed;
    BYTE *blocks;
    int32_t *scratch;
    size_t block_size;
    UINT32 used[QUEUE_BLOCKS];
} DecodeQueue;

/* Fill even a partially occupied endpoint buffer from the next native FLAC.
   Leave alignment padding exclusively to the end of the compatible run. */
static int seek_source(DecodeQueue *q, unsigned fraction) {
    drflac_uint64 total=q->decoder->totalPCMFrameCount;
    if (!fraction) return 1;
    if (!total || fraction>10000) return 0;
    drflac_uint64 start=(total-1)*fraction/10000;
    if (!drflac_seek_to_pcm_frame(q->decoder,start)) return 0;
    q->rate.start_frame=q->track_frames=start;
    return 1;
}

static unsigned read_album_frames(DecodeQueue *q, unsigned *last_track) {
    unsigned count=0;
    while (count<q->frames && !q->finished) {
        drflac *current=q->owned ? q->owned : q->decoder;
        unsigned got=(unsigned)drflac_read_pcm_frames_s32(current,q->frames-count,
            q->scratch+(size_t)count*current->channels);
        if (got) {
            count+=got;
            q->track_frames+=got;
            *last_track=q->track;
            continue;
        }
        if (current->totalPCMFrameCount && current->totalPCMFrameCount!=q->track_frames) {
            q->incomplete=1;
            q->finished=1;
            break;
        }
        drflac *next=q->open_next ? q->open_next(q->playlist,q->track) : NULL;
        if (!next || next->sampleRate!=current->sampleRate ||
            next->bitsPerSample!=current->bitsPerSample || next->channels!=current->channels) {
            if (next) drflac_close(next);
            q->finished=1;
            break;
        }
        if (q->owned) drflac_close(q->owned);
        q->owned=next;
        q->track++;
        q->track_frames=0;
    }
    return count;
}

static DWORD WINAPI decode_ahead(void *argument) {
    DecodeQueue *q=argument;
    HANDLE waits[]={q->stop,q->free_slots};
    unsigned index=0, produced=0;
    while (WaitForMultipleObjects(2,waits,FALSE,INFINITE)==WAIT_OBJECT_0+1) {
        q->block_track[index]=q->track;
        unsigned count=q->rate.filter ? read_half_rate(&q->rate,q->decoder,q->frames,q->scratch) : read_album_frames(q,&q->block_track[index]);
        drflac *last=q->owned ? q->owned : q->decoder;
        q->total[index]=last->totalPCMFrameCount;
        q->end_frame[index]=q->rate.filter ? q->rate.start_frame+2*q->rate.output_frames : q->track_frames;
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

