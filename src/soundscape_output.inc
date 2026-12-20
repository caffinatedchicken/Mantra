/* SPDX-License-Identifier: GPL-3.0-or-later */
// A standalone shared renderer. No track, visualisation feed or network source.
#include "soundscape_dsp.h"
// The single Storyteller output publishes only a recent activity timestamp.
static volatile LONG narration_tick;
DWORD WINAPI play_scene(void *context){
    ScenePlayer *p=context;
    IMMDeviceEnumerator *devices=NULL;
    IMMDevice *device=NULL;
    IAudioClient *client=NULL;
    IAudioRenderClient *render=NULL;
    HANDLE event=NULL;
    ScSynth *s=NULL;
    UINT32 capacity=0;
    BOOL started=FALSE,stopping=FALSE;
    HRESULT hr=CoInitializeEx(NULL,COINIT_MULTITHREADED);
    if(FAILED(hr))return (DWORD)hr;
#define SC_CHECK(expr) do{hr=(expr);if(FAILED(hr))goto cleanup;}while(0)
    SC_CHECK(CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,&IID_IMMDeviceEnumerator,(void**)&devices));
    SC_CHECK(IMMDeviceEnumerator_GetDevice(devices,p->device,&device));
    SC_CHECK(IMMDevice_Activate(device,&IID_IAudioClient,CLSCTX_ALL,NULL,(void**)&client));
    WAVEFORMATEX format={WAVE_FORMAT_IEEE_FLOAT,2,SC_RATE,SC_RATE*8,8,32,0};
    SC_CHECK(IAudioClient_Initialize(client,AUDCLNT_SHAREMODE_SHARED,
        AUDCLNT_STREAMFLAGS_EVENTCALLBACK|AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
        400000,0,&format,NULL));
    SC_CHECK(IAudioClient_GetBufferSize(client,&capacity));
    event=CreateEventW(NULL,FALSE,FALSE,NULL);
    if(!event){hr=HRESULT_FROM_WIN32(GetLastError());goto cleanup;}
    SC_CHECK(IAudioClient_SetEventHandle(client,event));
    SC_CHECK(IAudioClient_GetService(client,&IID_IAudioRenderClient,(void**)&render));
    s=calloc(1,sizeof(*s));
    if(!s){hr=E_OUTOFMEMORY;goto cleanup;}
    LARGE_INTEGER seedValue;
    QueryPerformanceCounter(&seedValue);
    HANDLE handles[]={p->stop,event};
    double duck=1;
    unsigned fade=SC_RATE/20,revision=0;
    for(;;){
        if(started){
            DWORD wait=stopping?WaitForSingleObject(event,300):WaitForMultipleObjects(2,handles,FALSE,2000);
            if(wait==WAIT_TIMEOUT || wait==WAIT_FAILED){hr=E_FAIL;break;}
            if(!stopping && wait==WAIT_OBJECT_0){stopping=TRUE;continue;}
        }else if(WaitForSingleObject(p->stop,0)==WAIT_OBJECT_0)break;
        UINT32 padding=0;
        SC_CHECK(IAudioClient_GetCurrentPadding(client,&padding));
        if(padding>=capacity)continue;
        UINT32 frames=capacity-padding;
        BYTE *buffer=NULL;
        SC_CHECK(IAudioRenderClient_GetBuffer(render,frames,&buffer));
        float *samples=(float*)buffer;
        // Hold the read lock for one render block so the UI can retire the
        // old PCM safely. Disk access and WASAPI calls stay outside this lock.
        AcquireSRWLockShared(&p->lock);
        SceneMix target=p->mix;
        unsigned request=p->revision;
        if(!started)sc_init(s,&target,seedValue.LowPart);
        else if(request!=revision)sc_restart(s,&target);
        revision=request;
        if(p->preview){
            for(UINT32 i=0;i<frames;i++,s->frame++){
                unsigned pos=(unsigned)s->frame;
                double level=pos>=p->clip.frames?0:
                    .30*fmin(1,fmin(pos,p->clip.frames-pos)/480.0)/32768;
                for(int k=0;k<2;k++)
                    samples[2*i+k]=level?(float)(level*p->clip.pcm[2*pos+k]):0;
            }
        }else{
            if(s->clipRevision!=p->clip_revision){
                s->cursor=(SceneClipCursor){0};s->clipRamp=0;
                s->clipRevision=p->clip_revision;
            }
            s->clip=p->clip;
            sc_render(s,&target,samples,frames);
            DWORD tick=(DWORD)InterlockedCompareExchange(&narration_tick,0,0);
            wf_duck(samples,frames,&duck,target.world.enabled?target.world.duck:0,tick && GetTickCount()-tick<320);
            // The audio thread is the only publisher. Snapshot readers take
            // the exclusive lock between blocks, never during a render.
            p->live=s;
            p->live_revision=revision;
        }
        ReleaseSRWLockShared(&p->lock);
        if(stopping){
            for(UINT32 i=0;i<frames;i++){
                float level=(float)fade/(SC_RATE/20);
                samples[2*i]*=level;samples[2*i+1]*=level;
                if(fade)--fade;
            }
        }
        SC_CHECK(IAudioRenderClient_ReleaseBuffer(render,frames,0));
        if(!started){
            SC_CHECK(IAudioClient_Start(client));started=TRUE;
            InterlockedExchange(&p->running,1);
        }
        InterlockedExchange(&p->chant_slot,s->chant.slot);
        LONG elapsed=(LONG)(s->elapsed/SC_RATE);
        InterlockedExchange(&p->elapsed,elapsed);
        if(!stopping && ((p->preview && s->frame>=p->clip.frames) || (target.program && elapsed>=scene_seconds[target.program]))){
            Sleep(1000*capacity/SC_RATE+2);
            AcquireSRWLockShared(&p->lock);
            BOOL finished=p->revision==revision;
            ReleaseSRWLockShared(&p->lock);
            if(finished){hr=S_FALSE;break;}
        }
        if(!fade){Sleep(1000*capacity/SC_RATE+2);break;}
    }
cleanup:
    InterlockedExchange(&p->running,0);
    if(started)IAudioClient_Stop(client);
    if(render)IAudioRenderClient_Release(render);
    if(client)IAudioClient_Release(client);
    if(device)IMMDevice_Release(device);
    if(devices)IMMDeviceEnumerator_Release(devices);
    if(event)CloseHandle(event);
    AcquireSRWLockExclusive(&p->lock);
    p->live=NULL;
    ReleaseSRWLockExclusive(&p->lock);
    free(s);CoUninitialize();
    return (DWORD)hr;
#undef SC_CHECK
}
