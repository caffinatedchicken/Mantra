// SPDX-License-Identifier: GPL-3.0-or-later
// Offline Soundscapes bounce. Only the private render and fixed filenames
// enter the existing capability-free encoder profile.
#include "scene_render.h"
namespace scene_export {
namespace fs=std::filesystem;
namespace picker=rabbit::mix_export::folder_picker;
using rabbit::mix_export::field;
enum { Minutes=5801, FadeIn, FadeOut, Name, Folder, Browse, Status, Origin };
struct Job {
    SceneMix mix{};
    ScSynth snapshot{};
    std::vector<int16_t> pcm;
    bool live=false;
    int minutes=0,in=0,out=0;
    fs::path destination;
    HANDLE cancel=nullptr,thread=nullptr;
    std::atomic<int> progress{0};
    const wchar_t *error=nullptr;
    bool cancelled()const{return WaitForSingleObject(cancel,0)!=WAIT_TIMEOUT;}
    void join(){
        if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=nullptr;}
    }
    ~Job(){if(cancel){SetEvent(cancel);join();CloseHandle(cancel);}}
};

static bool render(Job &j,const fs::path &path,uint64_t frames){
    // Windows is little-endian. A 180-minute 24-bit stereo render fits RIFF.
    static_assert(uint64_t(SC_MAX_MINUTES)*60*SC_RATE*SC_BYTES+36<=UINT32_MAX);
    uint32_t size=(uint32_t)(frames*SC_BYTES);
    uint32_t header[]={0x46464952,size+36,0x45564157,0x20746d66,16,0x00020001,
                       SC_RATE,SC_RATE*SC_BYTES,0x00180006,0x61746164,size};
    std::ofstream wav(path,std::ios::binary);
    if(!wav.write((const char*)header,sizeof(header)))return false;
    auto s=std::make_unique<ScSynth>(j.snapshot);
    sc_prepare_export(s.get(),&j.mix,j.live,frames);
    constexpr unsigned block=4096;
    float samples[2*block];
    unsigned char bytes[SC_BYTES*block];
    while(s->elapsed<frames){
        if(j.cancelled())return false;
        unsigned n=(unsigned)std::min<uint64_t>(block,frames-s->elapsed);
        sc_pcm24(s.get(),&j.mix,j.in*SC_RATE,j.out*SC_RATE,samples,bytes,n);
        if(!wav.write((const char*)bytes,n*SC_BYTES))return false;
        j.progress=(int)(100*s->elapsed/frames);
    }
    wav.close();
    return bool(wav);
}
static bool encode(Job &j,EncoderSandbox &sandbox){
    wstring cmd=L"ffmpeg.exe -nostdin -v error -xerror -n -protocol_whitelist file -f wav -i mix.wav"
                L" -map 0:a:0 -map_metadata -1 -c:a flac -sample_fmt s32 -bits_per_raw_sample 24 mix.flac";
    PROCESS_INFORMATION pi{};
    if(!sandbox.launch(cmd,pi))return false;
    CloseHandle(pi.hThread);
    HANDLE handles[]={pi.hProcess,j.cancel};
    DWORD wait=WaitForMultipleObjects(2,handles,FALSE,900000);
    if(wait!=WAIT_OBJECT_0){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,INFINITE);}
    DWORD code=1;
    GetExitCodeProcess(pi.hProcess,&code);
    CloseHandle(pi.hProcess);
    return wait==WAIT_OBJECT_0 && !code;
}
// Cross-volume destinations also get an atomic, no-replace final rename.
static bool publish(Job &j,const fs::path &source,uint64_t frames){
    std::unique_ptr<drflac,decltype(&drflac_close)> f(drflac_open_file_w(source.c_str(),nullptr),drflac_close);
    if(!f || f->totalPCMFrameCount!=frames || f->sampleRate!=SC_RATE ||
       f->channels!=2 || f->bitsPerSample!=24)return false;
    f.reset();
    GUID guid;WCHAR id[40];
    if(FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid,id,40))return false;
    auto part=j.destination.parent_path()/(wstring(id)+L".part");
    if(!shield_local_picker::local(part) || !shield_local_picker::local(j.destination))return false;
    std::ifstream input(source,std::ios::binary);
    if(!input)return false;
    HANDLE file=CreateFileW(part.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE)return false;
    bool ok=true;
    char data[65536];
    while(input && !j.cancelled()){
        input.read(data,sizeof(data));
        DWORD n=(DWORD)input.gcount(),written=0;
        if(n && (!WriteFile(file,data,n,&written,nullptr) || written!=n)){ok=false;break;}
    }
    ok=ok && input.eof() && !input.bad() && !j.cancelled() && FlushFileBuffers(file);
    CloseHandle(file);
    if(ok && !j.cancelled() && MoveFileW(part.c_str(),j.destination.c_str()))return true;
    DeleteFileW(part.c_str());
    return false;
}
static const wchar_t *run(Job &j){
    LocalStorageAccess access;
    auto dir=j.destination.parent_path();
    std::error_code ec;
    if(access.status!=ERROR_SUCCESS || !shield_local_picker::local(j.destination) ||
       dir.native().size()+45>=MAX_PATH || !fs::is_directory(dir,ec))
        return L"Choose an existing local folder. Network paths and links are blocked.";
    if(fs::exists(j.destination,ec) || ec)return L"File already exists or is inaccessible. Choose another name.";
    WCHAR module[MAX_PATH];
    DWORD n=GetModuleFileNameW(nullptr,module,MAX_PATH);
    if(!n || n>=MAX_PATH)return L"Player folder unavailable.";
    auto encoder=fs::path(module).parent_path()/L"ffmpeg.exe";
    wstring failure;
    EncoderSandbox sandbox(failure);
    if(!shield_local_picker::local(encoder) || !sandbox.create() || !shield_plain_local(sandbox.dir.c_str()) ||
       !sandbox.stage(encoder,sandbox.dir/L"ffmpeg.exe"))return L"Offline sandbox or bundled FFmpeg unavailable.";
    uint64_t frames=uint64_t(j.minutes)*60*SC_RATE;
    auto wav=sandbox.dir/L"mix.wav",flac=sandbox.dir/L"mix.flac";
    ULARGE_INTEGER available{};
    if(!GetDiskFreeSpaceExW(sandbox.dir.c_str(),&available,nullptr,nullptr) ||
       available.QuadPart<2*frames*SC_BYTES+1048576 || !render(j,wav,frames))
        return L"Could not render audio. Allow about 2.1 GB of temporary space per hour.";
    if(j.cancelled() || !encode(j,sandbox))return L"FLAC encoding failed. Check free disk space.";
    fs::remove(wav,ec);
    j.progress=101;
    if(!shield_plain_local(flac.c_str()) || !publish(j,flac,frames))
        return L"Could not save FLAC. Check the name, folder and free space.";
    return nullptr;
}
static DWORD WINAPI worker(void *context){
    auto &j=*(Job*)context;
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    j.error=L"Could not export this mix.";
    if(SUCCEEDED(hr)){
        try{j.error=run(j);}catch(...){}
        CoUninitialize();
    }
    return 0;
}
static void controls(HWND h,bool enabled){
    for(int id=Minutes;id<=Browse;id++)EnableWindow(GetDlgItem(h,id),enabled);
    EnableWindow(GetDlgItem(h,IDOK),enabled);
}
static int number(HWND h,int id){
    auto s=field(h,id);
    if(s.empty() || s.size()>5 || s.find_first_not_of(L"0123456789")!=wstring::npos)return -1;
    return (int)wcstol(s.c_str(),nullptr,10);
}
static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM wp,LPARAM lp)try{
    auto j=(Job*)GetWindowLongPtrW(h,DWLP_USER);
    if(msg==WM_INITDIALOG){
        j=(Job*)lp;SetWindowLongPtrW(h,DWLP_USER,lp);theme_dialog(h);
        SetDlgItemTextW(h,Origin,j->live?
            L"Live mix captured. Layer levels stay here as the sounds keep evolving.":
            j->mix.program?L"Full timeline from the start. The transitions fit your chosen length.":
                           L"Steady mix from the start, using your current levels.");
        SetDlgItemInt(h,Minutes,j->mix.program?45:30,FALSE);
        SetDlgItemInt(h,FadeIn,5,FALSE);
        SetDlgItemInt(h,FadeOut,15,FALSE);
        WCHAR name[64]={};
        GetDlgItemTextW(GetParent(h),5702,name,64);
        SetDlgItemTextW(h,Name,rabbit::mix_export::valid_name(name)?name:L"Soundscape");
        auto folder=shield_local_picker::shortcut(shield_local_picker::Music);
        if(shield_local_picker::local(folder))SetDlgItemTextW(h,Folder,folder.c_str());
        SetDlgItemTextW(h,Status,L"Allow about 2.1 GB of temporary space per hour. Existing files are kept.");
        return TRUE;
    }
    if(!j)return FALSE;
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){
        if(j->thread){SetEvent(j->cancel);SetDlgItemTextW(h,Status,L"Cancelling…");}
        else EndDialog(h,IDCANCEL);
        return TRUE;
    }
    if(msg==WM_TIMER && j->thread){
        if(WaitForSingleObject(j->thread,0)==WAIT_OBJECT_0){
            KillTimer(h,1);j->join();
            if(j->error && j->cancelled()){EndDialog(h,IDCANCEL);return TRUE;}
            if(j->error){
                controls(h,true);
                SetDlgItemTextW(h,Status,j->error);
            }else{
                SetDlgItemTextW(h,Status,L"Saved FLAC successfully.");
                SetDlgItemTextW(h,IDCANCEL,L"Close");
                SetFocus(GetDlgItem(h,IDCANCEL));
            }
        }else if(!j->cancelled()){
            int p=j->progress.load();
            wstring text=p==101?L"Saving file…":p==100?L"Encoding FLAC…":
                L"Rendering audio  ·  "+std::to_wstring(p)+L"%";
            SetDlgItemTextW(h,Status,text.c_str());
        }
        return TRUE;
    }
    if(msg!=WM_COMMAND || j->thread)return FALSE;
    if(LOWORD(wp)==Browse){
        picker::State state{field(h,Folder),{},true};
        if(DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(2850),h,picker::dialog,(LPARAM)&state)==IDOK)
            SetDlgItemTextW(h,Folder,state.chosen.c_str());
        return TRUE;
    }
    if(LOWORD(wp)!=IDOK || !IsWindowEnabled(GetDlgItem(h,IDOK)))return FALSE;
    j->minutes=number(h,Minutes);j->in=number(h,FadeIn);j->out=number(h,FadeOut);
    if(!sc_export_valid(j->minutes,j->in,j->out)){
        SetDlgItemTextW(h,Status,L"Choose 1–180 whole minutes. Both fades together must fit inside the mix.");
        return TRUE;
    }
    auto name=field(h,Name);
    if(name.size()>=5 && !_wcsicmp(name.c_str()+name.size()-5,L".flac"))name.resize(name.size()-5);
    if(!rabbit::mix_export::valid_name(name) || name.front()==L' '){
        SetDlgItemTextW(h,Status,L"Enter a valid file name without a path.");return TRUE;
    }
    j->destination=fs::path(field(h,Folder))/(name+L".flac");
    j->progress=0;
    ResetEvent(j->cancel);
    if(!SetTimer(h,1,125,nullptr) || !(j->thread=CreateThread(nullptr,0,worker,j,0,nullptr))){
        KillTimer(h,1);SetDlgItemTextW(h,Status,L"Could not start export.");return TRUE;
    }
    controls(h,false);
    SetDlgItemTextW(h,Status,L"Preparing local export…");
    return TRUE;
}catch(...){
    SetDlgItemTextW(h,Status,L"Could not prepare the export. Check the folder and name.");
    return TRUE;
}
}
extern "C" void scene_export_open(HWND owner,ScenePlayer *p)try{
    auto j=std::make_unique<scene_export::Job>();
    // Only the UI thread replaces clip storage. Copy the immutable PCM
    // outside the render lock and before entering the modal message loop.
    if(p->clip.pcm)j->pcm.assign(p->clip.pcm,p->clip.pcm+2*p->clip.frames);
    AcquireSRWLockExclusive(&p->lock);
    j->mix=p->mix;
    j->live=p->live && p->live_revision==p->revision && p->live->clipRevision==p->clip_revision;
    if(j->live)j->snapshot=*p->live;
    ReleaseSRWLockExclusive(&p->lock);
    if(!j->live){
        LARGE_INTEGER seed;QueryPerformanceCounter(&seed);
        sc_init(&j->snapshot,&j->mix,seed.LowPart);
    }
    j->snapshot.clip={j->pcm.empty()?nullptr:j->pcm.data(),(unsigned)(j->pcm.size()/2)};
    j->cancel=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    if(!j->cancel || DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(5800),owner,
                                     scene_export::dialog,(LPARAM)j.get())==-1)
        MessageBoxW(owner,L"Cannot open the FLAC exporter.",L"Soundscapes",MB_OK);
}catch(...){
    MessageBoxW(owner,L"Could not capture this mix.",L"Soundscapes",MB_OK);
}
