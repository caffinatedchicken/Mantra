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
    drflac_uint64 *lengths, output_origin;
    unsigned output_track;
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

static unsigned read_album_frames(DecodeQueue *q, unsigned frames, void *dst, int floating) {
    unsigned count=0;
    while (count<frames && !q->finished) {
        drflac *current=q->owned ? q->owned : q->decoder;
        size_t offset=(size_t)count*current->channels;
        unsigned got=floating
            ? (unsigned)drflac_read_pcm_frames_f32(current,frames-count,(float*)dst+offset)
            : (unsigned)drflac_read_pcm_frames_s32(current,frames-count,(int32_t*)dst+offset);
        if (got) {
            count+=got;
            q->track_frames+=got;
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
        if (q->lengths) q->lengths[q->track]=q->track_frames;
        if (q->owned) drflac_close(q->owned);
        q->owned=next;
        q->track++;
        q->track_frames=0;
    }
    return count;
}

static unsigned read_float_album(void *context,unsigned frames,float *dst) {
    return read_album_frames(context,frames,dst,1);
}

static DWORD WINAPI decode_ahead(void *argument) {
    DecodeQueue *q=argument;
    HANDLE waits[]={q->stop,q->free_slots};
    unsigned index=0, produced=0;
    while (WaitForMultipleObjects(2,waits,FALSE,INFINITE)==WAIT_OBJECT_0+1) {
        unsigned count=q->rate.filter
            ? read_half_rate(&q->rate,q->decoder->channels,read_float_album,q,q->frames,q->scratch)
            : read_album_frames(q,q->frames,q->scratch,0);
        drflac *last=q->owned ? q->owned : q->decoder;
        q->block_track[index]=q->track;
        q->total[index]=last->totalPCMFrameCount;
        q->end_frame[index]=q->track_frames;
        if(q->rate.filter) {
            /* The filter reads ahead. Display the track whose output is being submitted. */
            drflac_uint64 end=q->rate.start_frame+2*q->rate.output_frames;
            while(q->output_track<q->track && end-q->output_origin>q->lengths[q->output_track])
                q->output_origin+=q->lengths[q->output_track++];
            q->block_track[index]=q->output_track;
            q->end_frame[index]=end-q->output_origin;
            if(q->output_track<q->track)q->total[index]=q->lengths[q->output_track];
        }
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

