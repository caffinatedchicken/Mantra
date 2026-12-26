// SPDX-License-Identifier: GPL-3.0-or-later
#include "book.h"
#include "story_mix.h"
// One shared endpoint client, independent of both music and Soundscapes.
// The producer publishes a single prefetched block. No I/O in this loop.
DWORD WINAPI book_render(void *context){
    BookPlayer *p=context;
    IMMDeviceEnumerator *devices=NULL;
    IMMDevice *device=NULL;
    IAudioClient *client=NULL;
    IAudioRenderClient *render=NULL;
    HANDLE event=NULL;
    UINT32 capacity=0;
    BOOL started=FALSE,last=FALSE,finished=FALSE;
    SceneClip active={0};
    static StoryDSP story; // Only one book renderer is active at a time.
    story.generation=0;
    unsigned serial=0,cursor=0,base=0,fade=0;
    uint64_t played=0;
    EqStage eq={0},old={0};
    double gain=0;
    HRESULT hr=CoInitializeEx(NULL,COINIT_MULTITHREADED);
    BOOL com=SUCCEEDED(hr);
    if(!com)goto cleanup;
#define BK_CHECK(expr) do{hr=(expr);if(FAILED(hr))goto cleanup;}while(0)
    BK_CHECK(CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,&IID_IMMDeviceEnumerator,(void**)&devices));
    BK_CHECK(IMMDeviceEnumerator_GetDevice(devices,p->device,&device));
    BK_CHECK(IMMDevice_Activate(device,&IID_IAudioClient,CLSCTX_ALL,NULL,(void**)&client));
    WAVEFORMATEX format={WAVE_FORMAT_PCM,2,CLIP_RATE,CLIP_RATE*4,4,16,0};
    BK_CHECK(IAudioClient_Initialize(client,AUDCLNT_SHAREMODE_SHARED,
        AUDCLNT_STREAMFLAGS_EVENTCALLBACK|AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
        400000,0,&format,NULL));
    BK_CHECK(IAudioClient_GetBufferSize(client,&capacity));
    event=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(!event){hr=E_FAIL;goto cleanup;}
    BK_CHECK(IAudioClient_SetEventHandle(client,event));
    BK_CHECK(IAudioClient_GetService(client,&IID_IAudioRenderClient,(void**)&render));
    HANDLE waits[]={p->stop,event};
    for(;;){
        if(started){
            DWORD wait=WaitForMultipleObjects(2,waits,FALSE,3000);
            if(wait==WAIT_OBJECT_0)break;
            if(wait!=WAIT_OBJECT_0+1){hr=E_FAIL;break;}
        }
        UINT32 padding=0;
        BK_CHECK(IAudioClient_GetCurrentPadding(client,&padding));
        if(padding>=capacity)continue;
        if(finished){
            AcquireSRWLockExclusive(&p->lock);
            if(serial!=p->revision)finished=FALSE;
            else if(!padding){p->state=BOOK_FINISHED;p->position=p->duration;}
            ReleaseSRWLockExclusive(&p->lock);
            if(finished){if(!padding)break;continue;}
        }
        UINT32 frames=capacity-padding,done=0;
        BYTE *buffer=NULL;
        BK_CHECK(IAudioRenderClient_GetBuffer(render,frames,&buffer));
        memset(buffer,0,frames*4);
        BOOL speaking=FALSE;
        while(done<frames){
            AcquireSRWLockExclusive(&p->lock);
            if(serial!=p->revision){
                serial=p->revision;base=p->target;cursor=0;played=0;
                free(active.pcm);active=(SceneClip){0};
                gain=0;fade=0;eq=(EqStage){0};
            }
            if(!active.pcm && p->next.pcm){
                active=p->next;p->next=(SceneClip){0};last=p->last;
                p->state=BOOK_PLAYING;SetEvent(p->wake);
            }
            if(p->paused || p->hold || !active.pcm){
                if(!active.pcm)p->state=BOOK_WAITING;
                ReleaseSRWLockExclusive(&p->lock);
                break;
            }
            VoiceTone tone=p->tone;
            double target=p->volume/100.0;
            unsigned n=min(frames-done,active.frames-cursor);
            played+=n;p->listened+=n;
            unsigned speed=p->speed;
            unsigned now=base+book_elapsed(played,CLIP_RATE,speed);
            p->position=min(now,p->duration-1);
            ReleaseSRWLockExclusive(&p->lock);
            EqSettings curve=voice_curve(tone);
            if(!fade && memcmp(&eq.settings,&curve,sizeof(curve))){
                old=eq;eq_configure(&eq,&curve,CLIP_RATE);fade=480;
            }
            int16_t *out=(int16_t*)buffer+2*done;
            memcpy(out,active.pcm+2*cursor,n*4);
            eq_render(&eq,&old,&fade,480,(uint8_t*)out,n,2,2,16);
            for(unsigned i=0;i<n;++i){
                gain+=fmax(-1.0/480,fmin(1.0/480,target-gain));
                out[2*i]=(int16_t)(out[2*i]*gain);
                out[2*i+1]=(int16_t)(out[2*i+1]*gain);
                if(abs((int)out[2*i])>300 || abs((int)out[2*i+1])>300)speaking=TRUE;
            }
            AcquireSRWLockShared(&p->storyLock);
            story_mix(&story,p->score,p->levels,out,n,serial,base,played-n,speed);
            ReleaseSRWLockShared(&p->storyLock);
            done+=n;cursor+=n;
            if(cursor==active.frames){
                free(active.pcm);active=(SceneClip){0};cursor=0;
                if(last){finished=TRUE;break;}
            }
        }
        if(speaking)InterlockedExchange(&narration_tick,(LONG)GetTickCount());
        BK_CHECK(IAudioRenderClient_ReleaseBuffer(render,finished?done:frames,0));
        if(!started){BK_CHECK(IAudioClient_Start(client));started=TRUE;}
    }
cleanup:
    InterlockedExchange(&narration_tick,0);
    if(started)IAudioClient_Stop(client);
    if(render)IAudioRenderClient_Release(render);
    if(client)IAudioClient_Release(client);
    if(device)IMMDevice_Release(device);
    if(devices)IMMDeviceEnumerator_Release(devices);
    if(event)CloseHandle(event);
    free(active.pcm);
    if(com)CoUninitialize();
    AcquireSRWLockExclusive(&p->lock);
    if(FAILED(hr)){p->state=BOOK_ERROR;p->failure=L"Shared audio unavailable. Check your selected output.";}
    ReleaseSRWLockExclusive(&p->lock);
    SetEvent(p->stop);
    return (DWORD)hr;
#undef BK_CHECK
}
