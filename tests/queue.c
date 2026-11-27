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
int main(int argc,char **argv){
    if(argc!=3)return 1;
    q.decoder=drflac_open_file(argv[1],NULL); if(!q.decoder)return 1;
    q.frames=73; q.width=atoi(argv[2]);
    q.block_size=q.frames*q.width*q.decoder->channels;
    q.blocks=malloc(QUEUE_BLOCKS*q.block_size);
    q.scratch=calloc(q.frames*q.decoder->channels,sizeof(*q.scratch));
    if(!q.blocks||!q.scratch)return 1;
    memset(q.blocks,0x55,QUEUE_BLOCKS*q.block_size);
    decode_ahead(&q);
    unsigned expected=(unsigned)((q.decoder->totalPCMFrameCount+q.frames-1)/q.frames)+1;
    drflac_close(q.decoder);free(q.blocks);free(q.scratch);
    return notifications!=expected || !primed;
}
