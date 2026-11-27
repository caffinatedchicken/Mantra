/* Exercise the actual producer with deterministic single-thread test handles.
   Every released ready block is consumed immediately by the test harness. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/pcm.h"
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_SIMD
#include "../third_party/dr_flac.h"
typedef unsigned UINT32, DWORD;
typedef unsigned char BYTE;
typedef void *HANDLE;
#define WINAPI
#define FALSE 0
#define INFINITE 0xffffffffU
#define WAIT_OBJECT_0 0
static unsigned WaitForMultipleObjects(unsigned n,HANDLE *h,unsigned all,unsigned timeout){return 1;}
static int ReleaseSemaphore(HANDLE,int,void *);
static int SetEvent(HANDLE);
#include "../src/decode_queue.h"
static DecodeQueue q;
static unsigned slot, notifications, primed;
static int tuning(void *unused){
    const char *mode=getenv("MANTRA_TEST_HZ");
    if(strcmp(mode,"live"))return atoi(mode);
    unsigned second=notifications*q.frames/(q.rate.filter?96000:q.decoder->sampleRate);
    return second==1?432:second==2?528:440;
}
static int SetEvent(HANDLE h) {primed++; return 1;}
static int ReleaseSemaphore(HANDLE h,int n,void *old) {
    unsigned count=q.used[slot];
    BYTE *data=q.blocks+slot*q.block_size;
    size_t length=(size_t)count*q.width*q.decoder->channels;
    if(fwrite(data,1,length,stdout)!=length) exit(2);
    for(size_t i=length;i<q.block_size;i++) if(data[i]!=0) exit(3);
    notifications++;
    slot=(slot+1)%QUEUE_BLOCKS;
    return 1;
}
static char **following;
static uint64_t total_frames;
static drflac *next_file(void *ctx,unsigned index) {
    if (!following[index]) return NULL;
    drflac *next=drflac_open_file(following[index],NULL);
    if (!next) exit(4);
    if(next->sampleRate==q.decoder->sampleRate && next->bitsPerSample==q.decoder->bitsPerSample && next->channels==q.decoder->channels)
        total_frames+=next->totalPCMFrameCount;
    return next;
}
int main(int argc,char **argv){
    if(argc<3)return 1;
    q.decoder=drflac_open_file(argv[1],NULL); if(!q.decoder)return 1;
    q.frames=73; q.width=atoi(argv[2]);
    if(argc>=4 && !strcmp(argv[3],"album")) {following=argv+4;q.open_next=next_file;}
    if(argc>=4 && !strcmp(argv[3],"convert")) {
        if(argc>4){
            following=argv+4;q.open_next=next_file;
            q.lengths=calloc(argc-4,sizeof(*q.lengths));if(!q.lengths)return 2;
        }
        int error;
        q.rate.valid=q.width*8;
        q.rate.filter=speex_resampler_init(q.decoder->channels,192000,96000,10,&error);
        if(!q.rate.filter || error || speex_resampler_skip_zeros(q.rate.filter))return 1;
    }
    const char *seek=getenv("MANTRA_TEST_SEEK");
    if(seek && !seek_source(&q,(unsigned)atoi(seek)))return 2;
    uint64_t start=q.track_frames;
    q.block_size=q.frames*q.width*q.decoder->channels;
    q.blocks=malloc(QUEUE_BLOCKS*q.block_size);
    q.scratch=calloc(q.frames*q.decoder->channels,sizeof(*q.scratch));
    if(!q.blocks||!q.scratch)return 1;
    memset(q.blocks,0x55,QUEUE_BLOCKS*q.block_size);
    if(getenv("MANTRA_TEST_HZ")){
        q.read_tuning=tuning;
        q.pitch=pitch_open(q.rate.filter?96000:q.decoder->sampleRate,q.decoder->channels,q.frames,q.width*8);
        if(!q.pitch)return 2;
    }
    decode_ahead(&q);pitch_close(q.pitch);
    uint64_t frames=total_frames+q.decoder->totalPCMFrameCount-start;
    if(q.rate.filter){frames=(frames+1)/2;speex_resampler_destroy(q.rate.filter);}
    unsigned expected=(unsigned)((frames+q.frames-1)/q.frames)+1;
    if(q.owned) drflac_close(q.owned);
    drflac_close(q.decoder);free(q.lengths);free(q.blocks);free(q.scratch);
    return notifications!=expected || !primed || q.rate.failed || q.incomplete;
}
