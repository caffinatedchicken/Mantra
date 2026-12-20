/* SPDX-License-Identifier: GPL-3.0-or-later */
#define COBJMACROS
#include <initguid.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ksmedia.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "audio.h"
#include "mp3_path.h"
#include "pcm.h"
#include "volume.h"
#include "output_policy.h"
#include "formats.h"
#define DR_FLAC_NO_PICTURE_METADATA_MALLOC
#define DR_FLAC_IMPLEMENTATION
#define DR_FLAC_NO_SIMD
#include "../third_party/dr_flac.h"

#define DR_MP3_IMPLEMENTATION
#include "music_decoder.h"
#include "share_stream.h"
#include "shield_web.h"
#include "stream_lights.h"
extern int stream_light_state(void);

void visual_pcm(const BYTE*,unsigned,unsigned,unsigned,unsigned);
static void report(Playback *p, const wchar_t *message) {
    Notice *n = calloc(1,sizeof(*n));
    if (!n) return;
    n->generation = p->generation;
    swprintf(n->text,1400,L"%ls",message);
    if (!PostMessageW(p->window,WM_AUDIO,0,(LPARAM)n)) free(n);
}

static WAVEFORMATEXTENSIBLE format_for(MusicDecoder *f, PcmLayout layout, unsigned rate) {
    WAVEFORMATEXTENSIBLE w = {0};
    w.Format.wFormatTag = layout.plain ? WAVE_FORMAT_PCM : WAVE_FORMAT_EXTENSIBLE;
    w.Format.nChannels = f->channels;
    w.Format.nSamplesPerSec = rate;
    w.Format.wBitsPerSample = layout.width;
    w.Format.nBlockAlign = f->channels * (layout.width/8);
    w.Format.nAvgBytesPerSec = rate * w.Format.nBlockAlign;
    w.Format.cbSize = layout.plain ? 0 : 22;
    w.Samples.wValidBitsPerSample = layout.valid;
    w.dwChannelMask = f->channels == 1 ? SPEAKER_FRONT_CENTER : SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
    w.SubFormat = KSDATAFORMAT_SUBTYPE_PCM;
    return w;
}

#include <stdbool.h>
extern void *nav_stream(const wchar_t*,HANDLE);
extern size_t nav_read(void*,void*,size_t);
extern bool nav_seek(void*,int,int);
extern size_t nav_pos(void*);
extern void nav_close(void*);
static drflac_bool32 stream_seek(void *p,int off,drflac_seek_origin origin){return nav_seek(p,off,origin);}
static drflac_bool32 stream_tell(void *p,drflac_int64 *pos){*pos=nav_pos(p);return DRFLAC_TRUE;}
static drmp3_bool32 mp3_seek_bytes(void *p,int off,drmp3_seek_origin origin){
    return origin!=DRMP3_SEEK_END && nav_seek(p,off,origin);
}
#include "decode_queue.h"

static int read_tuning(void *context){
    Playback *p=context;
    return (int)InterlockedCompareExchange(&p->tuning,0,0);
}

static size_t share_read(void *stream,void *output,size_t count){
    int n=ShieldRead((uintptr_t)stream,output,count>INT_MAX?INT_MAX:(int)count);
    return n>0?(size_t)n:0;
}
static drflac_bool32 share_seek(void *stream,int offset,drflac_seek_origin origin){
    return ShieldSeek((uintptr_t)stream,offset,origin)>=0;
}
static drflac_bool32 share_tell(void *stream,drflac_int64 *position){
    *position=ShieldSeek((uintptr_t)stream,0,SEEK_CUR);
    return *position>=0;
}
static drmp3_bool32 share_mp3_seek(void *stream,int offset,drmp3_seek_origin origin){
    return ShieldSeek((uintptr_t)stream,offset,origin)>=0;
}
static int share_alive(void *stream){return ShieldAlive((uintptr_t)stream);}
static void share_close(void *stream){ShieldClose((uintptr_t)stream);}
static MusicDecoder *open_share_track(const wchar_t *path,HWND owner,int prompt){
    uintptr_t id=0;
    DWORD error=open_share(path,owner,0,prompt,&id);
    if(error){
        if(!prompt)fwprintf(stderr,L"Protected open returned %lu\n",error);
        return NULL;
    }
    void *stream=(void*)id;
    MusicDecoder *d=mp3_path(path)?open_mp3(share_read,share_mp3_seek,stream):
        wrap_flac(drflac_open(share_read,share_seek,share_tell,stream,NULL));
    if(!d){share_close(stream);return NULL;}
    d->source_alive=share_alive;d->source=stream;d->close_source=share_close;
    return d;
}
static MusicDecoder *open_disk_track(const wchar_t *path){
    if(!mp3_path(path))return wrap_flac(drflac_open_file_w(path,NULL));
    MusicDecoder *d=calloc(1,sizeof(*d));
    if(!d)return NULL;
    d->mp3=calloc(1,sizeof(*d->mp3));
    if(!d->mp3 || !drmp3_init_file_w(d->mp3,path,NULL)){free(d->mp3);free(d);return NULL;}
    describe_mp3(d);return d;
}

static void close_disk_lease(void *lease){CloseHandle((HANDLE)lease);}
static MusicDecoder *open_local_track(const wchar_t *path,HWND owner,int prompt){
    if(shield_plain_local(path))return open_disk_track(path);
    GUID adapter;
    HANDLE lease=NULL;
    if(shield_request_mode(&adapter,&lease)!=ERROR_SUCCESS)return NULL;
    if(!lease)return open_share_track(path,owner,prompt);
    // Keep an ordinary network file open only while the player remains
    // unprotected. Adapter selection and this lease share the same lock.
    MusicDecoder *decoder=open_disk_track(path);
    if(!decoder){CloseHandle(lease);return NULL;}
    decoder->source=lease;
    decoder->close_source=close_disk_lease;
    return decoder;
}

/* Package test uses the same decoder and file callbacks as playback. */
int verify_local_flac(const wchar_t *path){
    if(!shield_plain_local(path))return 1;
    MusicDecoder *d=open_local_track(path,NULL,0);
    if(!d)return 1;
    uint64_t frames=0;
    int32_t pcm[256*8];
    if(d->flac && !d->source && d->channels>0 && d->channels<=8){
        unsigned n;
        while((n=music_read(d,256,pcm,0))!=0)frames+=n;
    }
    int ok=frames>0 && frames==d->totalPCMFrameCount;
    music_close(d);
    return ok?0:1;
}

int verify_share_pcm(const wchar_t *path,BOOL hold){
    if(!protected_share(path))return 1;
    MusicDecoder *d=open_local_track(path,NULL,0);
    if(!d)return 1;
    int32_t frame[8];
    int ok=d->source && d->flac && d->channels<=8 && music_read(d,1,frame,0)==1;
    if(ok && hold){
        DWORD n;char token;
        if(!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),"R",1,&n,NULL) || n!=1 ||
           !ReadFile(GetStdHandle(STD_INPUT_HANDLE),&token,1,&n,NULL) || n!=1 || token!='R')ok=0;
        else ok=music_read(d,1,frame,0)==1;
    }
    music_close(d);
    return ok?0:1;
}

static MusicDecoder *open_following(void *context,unsigned index) {
    Playback *p=context;
    index+=p->base_index+1;
    if(index>=p->following_count || WaitForSingleObject(p->stop,0)==WAIT_OBJECT_0)return NULL;
    if(!wcsncmp(p->following[index],L"nav://",6))return NULL;
    return open_local_track(p->following[index],p->window,1);
}

static void progress(Playback *p,unsigned track,unsigned rate,ULONGLONG frame,ULONGLONG total) {
    AcquireSRWLockExclusive(&p->progress_lock);
    p->progress_track=track;
    p->progress_rate=rate;
    p->progress_total=total;
    p->progress_frame=frame>total ? total : frame;
    ReleaseSRWLockExclusive(&p->progress_lock);
}

DWORD WINAPI play_audio(void *argument) {
    Playback *p = argument;
    MusicDecoder *f = NULL;void *remote=NULL;
    IMMDeviceEnumerator *devices = NULL;
    IMMDevice *device = NULL;
    IAudioClient *client = NULL;
    IAudioRenderClient *render = NULL;
    HANDLE event = NULL;
    DecodeQueue queue={0};
    HANDLE producer=NULL;
    unsigned slot=0;
    int convert=p->convert;
    wchar_t message[1400], source[128]=L"";
    const wchar_t *stage = L"Open FLAC";
    HRESULT hr = CoInitializeEx(NULL,COINIT_MULTITHREADED);
    int com = SUCCEEDED(hr), running = 0;
    if (!com) goto done;
    if(!wcsncmp(p->file,L"nav://",6)){
        stage=L"Open original server audio (check HTTPS login)";
        remote=nav_stream(p->file,p->stop);
        if(remote)f=mp3_path(p->file)?open_mp3(nav_read,mp3_seek_bytes,remote):wrap_flac(drflac_open(nav_read,stream_seek,stream_tell,remote,NULL));
    }else f=open_local_track(p->file,p->window,1);
    if (!f) { hr=E_FAIL; goto done; }
    if(f->mp3)swprintf(source,128,L"MP3 (lossy) / %u Hz / %u ch / decoded to 16-bit PCM",f->sampleRate,f->channels);
    else swprintf(source,128,L"FLAC %u-bit / %u Hz / %u ch",f->bitsPerSample,f->sampleRate,f->channels);
    if (f->channels > 2 || (f->bitsPerSample != 16 && f->bitsPerSample != 24 && f->bitsPerSample != 32)) {
        stage=L"This build supports mono/stereo 16-, 24- and 32-bit FLAC"; hr=E_INVALIDARG; goto done;
    }
#define CHECK(call) do { hr=(call); if (FAILED(hr)) goto done; } while(0)
    stage=L"Open selected Windows device";
    CHECK(CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_ALL,&IID_IMMDeviceEnumerator,(void**)&devices));
    CHECK(IMMDeviceEnumerator_GetDevice(devices,p->device,&device));
    CHECK(IMMDevice_Activate(device,&IID_IAudioClient,CLSCTX_ALL,NULL,(void**)&client));
    if (p->convert && f->sampleRate!=192000) {stage=L"Source changed";hr=E_INVALIDARG;goto done;}
    convert=!p->shared && use_96_khz(f->sampleRate,p->always96,p->convert);
    unsigned rate=convert ? 96000 : f->sampleRate;
    WAVEFORMATEXTENSIBLE w;
    UINT32 frames=0,mix_rate=0,mix_bits=0,mix_channels=0;
    if(p->shared){
        stage=L"Open shared Windows audio session";
        WAVEFORMATEX *mix=NULL;
        CHECK(IAudioClient_GetMixFormat(client,&mix));
        mix_rate=mix->nSamplesPerSec;mix_bits=mix->wBitsPerSample;mix_channels=mix->nChannels;
        CoTaskMemFree(mix);
        w=format_for(f,(PcmLayout){32,32,0},rate);
        hr=IAudioClient_Initialize(client,AUDCLNT_SHAREMODE_SHARED,
            AUDCLNT_STREAMFLAGS_EVENTCALLBACK|AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
            400000,0,&w.Format,NULL);
    }else{
        int supported = 0;
        for (size_t i=0;i<PCM_LAYOUT_COUNT;i++) {
            PcmLayout layout=pcm_layouts[i];
            if (layout.valid<f->bitsPerSample) continue;
            w=format_for(f,layout,rate);
            hr=IAudioClient_IsFormatSupported(client,AUDCLNT_SHAREMODE_EXCLUSIVE,&w.Format,NULL);
            if (hr==S_OK) {supported=1;break;}
            if (FAILED(hr) && hr!=AUDCLNT_E_UNSUPPORTED_FORMAT && hr!=E_INVALIDARG) {
                stage=L"Windows could not probe the selected device";
                goto done;
            }
        }
        if (!supported) {
            if (!convert && rate==192000) PostMessageW(p->window,WM_OFFER_96,p->generation,0);
            stage=convert ? L"Device rejected the 96 kHz output format" : L"Device rejected the original PCM format";hr=AUDCLNT_E_UNSUPPORTED_FORMAT;goto done;}
        stage=L"Open exclusive session (device may be busy)";
        REFERENCE_TIME period=0;
        CHECK(IAudioClient_GetDevicePeriod(client,&period,NULL));
        if (period<400000) period=400000; /* 40 ms: music playback can tolerate latency. */
        hr=IAudioClient_Initialize(client,AUDCLNT_SHAREMODE_EXCLUSIVE,AUDCLNT_STREAMFLAGS_EVENTCALLBACK,period,period,&w.Format,NULL);
        if (hr==AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) {
            CHECK(IAudioClient_GetBufferSize(client,&frames));
            period=(10000000LL*frames+rate/2)/rate;
            IAudioClient_Release(client); client=NULL;
            CHECK(IMMDevice_Activate(device,&IID_IAudioClient,CLSCTX_ALL,NULL,(void**)&client));
            hr=IAudioClient_Initialize(client,AUDCLNT_SHAREMODE_EXCLUSIVE,AUDCLNT_STREAMFLAGS_EVENTCALLBACK,period,period,&w.Format,NULL);
        }
    }
    if (FAILED(hr)) goto done;
    CHECK(IAudioClient_GetBufferSize(client,&frames));
    event=CreateEventW(NULL,FALSE,FALSE,NULL);
    if (!event) {hr=HRESULT_FROM_WIN32(GetLastError());goto done;}
    CHECK(IAudioClient_SetEventHandle(client,event));
    CHECK(IAudioClient_GetService(client,&IID_IAudioRenderClient,(void**)&render));
    queue.playlist=p; queue.open_next=(f->mp3 || p->repeat_one) ? NULL : open_following;
    queue.decoder=f; queue.frames=frames; queue.width=w.Format.wBitsPerSample/8;
    queue.stop=p->stop; queue.block_size=(size_t)frames*w.Format.nBlockAlign;
    queue.blocks=calloc(QUEUE_BLOCKS,queue.block_size);
    queue.scratch=calloc((size_t)frames*f->channels,sizeof(*queue.scratch));
    if (!queue.blocks || !queue.scratch) {hr=E_OUTOFMEMORY;goto done;}
    queue.free_slots=CreateSemaphoreW(NULL,QUEUE_BLOCKS,QUEUE_BLOCKS,NULL);
    queue.ready_slots=CreateSemaphoreW(NULL,0,QUEUE_BLOCKS,NULL);
    queue.primed=CreateEventW(NULL,TRUE,FALSE,NULL);
    if (!queue.free_slots || !queue.ready_slots || !queue.primed) {hr=E_FAIL;goto done;}
    if (convert) {
        /* A one-track retry only authorizes conversion of the current track. */
        if(!p->always96)queue.open_next=NULL;
        if(queue.open_next && p->following_count>p->base_index){
            queue.lengths=calloc(p->following_count-p->base_index,sizeof(*queue.lengths));
            if(!queue.lengths){hr=E_OUTOFMEMORY;goto done;}
        }
        int error=0;
        queue.rate.valid=w.Samples.wValidBitsPerSample;
        queue.rate.filter=speex_resampler_init(f->channels,192000,96000,10,&error);
        if (!queue.rate.filter || error || speex_resampler_skip_zeros(queue.rate.filter)) {
            stage=L"Start sample-rate converter"; hr=E_FAIL; goto done;
        }
    }
    queue.pitch=pitch_open(rate,f->channels,frames,w.Samples.wValidBitsPerSample);
    if(!queue.pitch){stage=L"Prepare tuning processor";hr=E_OUTOFMEMORY;goto done;}
    queue.read_tuning=read_tuning;
    if (!seek_source(&queue,p->seek_fraction)) {stage=L"Seek in track";hr=E_FAIL;goto done;}
    progress(p,p->base_index,f->sampleRate,queue.track_frames,f->totalPCMFrameCount);
    producer=CreateThread(NULL,0,decode_ahead,&queue,0,NULL);
    if (!producer) {hr=HRESULT_FROM_WIN32(GetLastError());goto done;}
    if (convert) report(p,L"Preparing 96 kHz audio...");
    HANDLE startup[]={p->stop,queue.primed};
    DWORD ready=WaitForMultipleObjects(2,startup,FALSE,INFINITE);
    if (ready==WAIT_OBJECT_0) goto done;
    if (ready!=WAIT_OBJECT_0+1) {stage=L"Waiting for decoded audio";hr=E_FAIL;goto done;}
    stage=L"Stream interrupted";
    HANDLE handles[]={p->stop,event};
    unsigned announced=0,last_hz=0;
    int last_volume=-1,last_eq=-1;
    unsigned offset=0;
    BOOL refill=FALSE;
    EqStage eq={0},previous_eq={0};
    unsigned fade_frames=rate/100,fade_left=0;
    InterlockedExchange(&p->eq_rate,rate);
    for (;;) {
        if (WaitForSingleObject(p->stop,0)==WAIT_OBJECT_0) goto done;
        if (running && !refill) {
            DWORD wait=WaitForMultipleObjects(2,handles,FALSE,3000);
            if (wait==WAIT_OBJECT_0) goto done;
            if (wait!=WAIT_OBJECT_0+1) {hr=HRESULT_FROM_WIN32(ERROR_TIMEOUT);goto done;}
        }
        refill=FALSE;
        if (InterlockedCompareExchange(&p->paused,0,0)) {
            int resume_stream=running;
            if (running) {CHECK(IAudioClient_Stop(client));running=0;}
            while (InterlockedCompareExchange(&p->paused,0,0))
                if (WaitForSingleObject(p->stop,30)==WAIT_OBJECT_0) goto done;
            if (resume_stream) {CHECK(IAudioClient_Start(client));running=1;}
            continue;
        }
        UINT32 available=frames;
        if(p->shared){
            UINT32 padding=0;
            CHECK(IAudioClient_GetCurrentPadding(client,&padding));
            if(padding>=frames)continue;
            available=frames-padding;
        }
        if (!offset && WaitForSingleObject(queue.ready_slots,0)!=WAIT_OBJECT_0) {
            if(remote && running){
                BYTE *silent=NULL;CHECK(IAudioRenderClient_GetBuffer(render,available,&silent));
                CHECK(IAudioRenderClient_ReleaseBuffer(render,available,AUDCLNT_BUFFERFLAGS_SILENT));
                if(last_hz){report(p,L"Buffering server audio…");last_hz=0;}
                continue;
            }
            stage=L"PCM buffer underrun (decoder did not keep up)"; hr=E_FAIL; goto done;
        }
        unsigned got=queue.used[slot];
        if (!got) {
            if (queue.rate.failed || queue.incomplete) {stage=L"Incomplete audio stream";hr=E_FAIL;goto done;}
            /* Let the last endpoint buffer drain before stopping. */
            WaitForSingleObject(p->stop,(DWORD)((1000ULL*frames+rate-1)/rate)+2);
            report(p,p->shared?L"Finished. Shared output released.":L"Finished. Exclusive output released.");
            PostMessageW(p->window,WM_TRACK_ENDED,p->generation,0);break;
        }
        BYTE *dst=NULL;
        unsigned count=min(got-offset,available);
        unsigned submit=p->shared?count:frames;
        CHECK(IAudioRenderClient_GetBuffer(render,submit,&dst));
        BYTE *samples=queue.blocks+slot*queue.block_size+(size_t)offset*w.Format.nBlockAlign;
        memcpy(dst,samples,(size_t)submit*w.Format.nBlockAlign);
        EqSettings settings;
        AcquireSRWLockShared(&p->eq_lock);settings=p->eq;ReleaseSRWLockShared(&p->eq_lock);
        if(!fade_left && memcmp(&settings,&eq.settings,sizeof(settings))){
            previous_eq=eq;
            eq_configure(&eq,&settings,rate);
            fade_left=fade_frames;
        }
        int processing=eq_processing(&eq) || (fade_left && eq_processing(&previous_eq));
        eq_render(&eq,&previous_eq,&fade_left,fade_frames,dst,count,f->channels,queue.width,w.Samples.wValidBitsPerSample);
        int volume=InterlockedCompareExchange(&p->volume,0,0);
        attenuate_pcm(dst,(size_t)count*f->channels,queue.width,w.Samples.wValidBitsPerSample,volume);
        CHECK(IAudioRenderClient_ReleaseBuffer(render,submit,0));
        visual_pcm(samples,count,f->channels,queue.width,rate);
        offset+=count;
        refill=p->shared && submit<available;
        if(queue.block_track[slot]!=announced){
            announced=queue.block_track[slot];
            PostMessageW(p->window,WM_ALBUM_POSITION,p->generation,p->base_index+announced);
        }
        progress(p,p->base_index+announced,f->sampleRate,queue.end_frame[slot],queue.total[slot]);
        unsigned active_hz=queue.block_hz[slot];
        if(offset==got){
            offset=0;slot=(slot+1)%QUEUE_BLOCKS;
            ReleaseSemaphore(queue.free_slots,1,NULL);
        }
        if (!running) {
            CHECK(IAudioClient_Start(client));running=1;
        }
        if(active_hz!=last_hz || volume!=last_volume || processing!=last_eq){
            last_eq=processing;
            last_volume=volume;
            last_hz=active_hz;
            wchar_t dsp[190];
            if(active_hz==440)wcscpy(dsp,convert ? L"DSP: sample-rate conversion | 192000 -> 96000 Hz" : L"DSP: off | Resampling: off");
            else swprintf(dsp,190,L"DSP: pitch A4 440 -> %u Hz | %ls",active_hz,convert?L"192000 -> 96000 Hz":L"Original sample rate");
            if(volume<100){
                if(!convert && active_hz==440)dsp[0]=0;
                size_t prefix=wcslen(dsp);
                swprintf(dsp+prefix,190-prefix,L"%lsDSP: volume %d%%",prefix?L" | ":L"",volume);
            }
            if(processing){
                if(!convert && active_hz==440 && volume==100)dsp[0]=0;
                wcscat(dsp,*dsp?L" | EQ on":L"DSP: EQ on");
            }
            if(processing || active_hz!=440 || volume<100 || convert)wcscat(dsp,L" | Bit-perfect: no");
            if(p->shared){
                if(!processing && active_hz==440 && volume==100)wcscpy(dsp,L"Player DSP: off");
                swprintf(message,1400,L"Signal Path · %ls\r\n%ls | WASAPI Shared\r\nStream: %u Hz | Windows mixer: %u-bit / %u Hz / %u ch\r\n%ls | Bit-perfect output unverified",source,dsp,rate,mix_bits,mix_rate,mix_channels,p->label);
            }else
            swprintf(message,1400,L"Signal Path · %ls\r\nDecoder: integer PCM | %ls\r\nDriver accepted: %u valid bits in %u-bit PCM / %u Hz / WASAPI Exclusive\r\n%ls | DAC internals: unverified",source,dsp,w.Samples.wValidBitsPerSample,w.Format.wBitsPerSample,rate,p->label);
            report(p,message);
        }
    }
done:
    if (running) IAudioClient_Stop(client);
    if (render) IAudioRenderClient_Release(render);
    if (client) IAudioClient_Release(client);
    if (device) IMMDevice_Release(device);
    if (devices) IMMDeviceEnumerator_Release(devices);
    if (producer) {SetEvent(p->stop);WaitForSingleObject(producer,INFINITE);CloseHandle(producer);}
    if (queue.primed) CloseHandle(queue.primed);
    if (queue.free_slots) CloseHandle(queue.free_slots);
    if (queue.ready_slots) CloseHandle(queue.ready_slots);
    if (queue.rate.filter) speex_resampler_destroy(queue.rate.filter);
    pitch_close(queue.pitch);
    free(queue.lengths); free(queue.blocks); free(queue.scratch);
    if (event) CloseHandle(event);
    if (queue.owned) music_close(queue.owned);
    if (f) music_close(f);
    nav_close(remote);
    if (com) CoUninitialize();
    if (FAILED(hr)) {
        if(!wcsncmp(p->file,L"nav://",6) && stream_light_state()==LINK_PROXY_FAILED){
            report(p,L"Could not stream through CLUCKIFY (127.0.0.1:3687). Direct access is disabled.");
            return 0;
        }
        swprintf(message,1400,L"%ls\r\n%ls (0x%08lX).\r\nPlayback stopped. No automatic output fallback.",source,stage,(unsigned long)hr);
        report(p,message);
        if (convert && hr!=AUDCLNT_E_UNSUPPORTED_FORMAT)
            PostMessageW(p->window,WM_OFFER_96,p->generation,0);
    }
    return 0;
}

#include "soundscape_output.inc"
#include "book_output.inc"
