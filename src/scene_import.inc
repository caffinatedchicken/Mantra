// SPDX-License-Identifier: GPL-3.0-or-later
// Included once in navidrome.cpp beside Album Forge to reuse its verified
// capability-free AppContainer. No source path or clip name goes to FFmpeg.
#include <cstdint>
#include "story.h"
#include <bcrypt.h>
namespace scene_import {
namespace fs=std::filesystem;
static fs::path library(bool story=false){
    wchar_t root[MAX_PATH];
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",root,MAX_PATH);
    if(!n || n>=MAX_PATH || !shield_plain_local(root))return {};
    auto dir=fs::path(root)/L"MANTRA"/L"Soundscapes"/(story?L"Soundtracks":L"Clips");
    if(dir.native().size()+CLIP_NAME+12>=MAX_PATH || !shield_plain_local(dir.c_str()))return {};
    return dir;
}
static fs::path file(const wchar_t *name,bool story=false){
    auto dir=library(story);
    if(dir.empty() || !clip_name_valid(name))return {};
    auto path=dir/(L"clip-"+wstring(name)+L".flac");
    if(!shield_plain_local(path.c_str()))return {};
    return path;
}
static bool decode(const fs::path &path,SceneClip &out,ClipImport *job=nullptr,bool story=false){
    if(path.empty() || !shield_plain_local(path.c_str()))return false;
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    std::streamoff size=in.tellg();
    if(size<=0 || size>(story?128:32)*1024*1024)return false;
    std::unique_ptr<BYTE,decltype(&free)> bytes((BYTE*)malloc((size_t)size),free);
    if(!bytes || !in.seekg(0) || !in.read((char*)bytes.get(),size))return false;
    std::unique_ptr<drflac,decltype(&drflac_close)> f(drflac_open_memory(bytes.get(),(size_t)size,nullptr),drflac_close);
    if(!f || f->channels!=2 || f->sampleRate!=CLIP_RATE || f->bitsPerSample!=16 ||
       !f->totalPCMFrameCount || f->totalPCMFrameCount>CLIP_RATE*(story?STORY_SECONDS:CLIP_SECONDS))return false;
    unsigned frames=(unsigned)f->totalPCMFrameCount;
    if(job){
        unsigned requested=(unsigned)(job->end-job->start)*CLIP_RATE;
        if(frames+CLIP_RATE/20<requested || frames>requested)return false;
    }
    auto pcm=(int16_t*)malloc(frames*2*sizeof(int16_t));
    if(!pcm || drflac_read_pcm_frames_s16(f.get(),frames,pcm)!=frames){free(pcm);return false;}
    out={pcm,frames};
    if(job){job->size=(DWORD)size;job->flac=bytes.release();}
    return true;
}
static const wchar_t *convert(ClipImport &job){
    LocalStorageAccess access;
    if(access.status!=ERROR_SUCCESS || library(job.story!=nullptr).empty() || !shield_plain_local(job.source))
        return L"Choose a file on a local drive. Network paths and links are blocked.";
    if(job.start<0 || job.end<=job.start || job.end-job.start>(job.story?STORY_SECONDS:CLIP_SECONDS))return L"Invalid time range.";
    fs::path input(job.source);
    wstring ext=input.extension().wstring(),format;
    if(!_wcsicmp(ext.c_str(),L".mp4") || !_wcsicmp(ext.c_str(),L".m4a"))format=L"mov";
    else if(!_wcsicmp(ext.c_str(),L".webm") || !_wcsicmp(ext.c_str(),L".mkv"))format=L"matroska";
    else if(!_wcsicmp(ext.c_str(),L".flac"))format=L"flac";
    else if(!_wcsicmp(ext.c_str(),L".mp3"))format=L"mp3";
    else if(!_wcsicmp(ext.c_str(),L".wav"))format=L"wav";
    else return L"Unsupported file extension.";
    WCHAR module[MAX_PATH];
    DWORD n=GetModuleFileNameW(nullptr,module,MAX_PATH);
    if(!n || n>=MAX_PATH)return L"Player folder unavailable.";
    auto encoder=fs::path(module).parent_path()/L"ffmpeg.exe";
    if(!shield_plain_local(encoder.c_str()))return L"The bundled FFmpeg must be local.";
    std::error_code ec;
    auto size=fs::file_size(input,ec);
    if(ec || !size || size>2147483648ULL)return L"Choose a readable local file up to 2 GB.";
    wstring failure;
    EncoderSandbox sandbox(failure);
    if(!sandbox.create() || !shield_plain_local(sandbox.dir.c_str()) ||
       !sandbox.stage(encoder,sandbox.dir/L"ffmpeg.exe"))return L"Offline sandbox or bundled FFmpeg unavailable.";
    // Keep cancellation responsive during the private copy of a large video.
    {
        std::ifstream source(input,std::ios::binary);
        std::ofstream staged(sandbox.dir/L"source.media",std::ios::binary);
        char buffer[65536];
        while(size){
            if(WaitForSingleObject(job.cancel,0)!=WAIT_TIMEOUT)return L"Cancelled.";
            auto count=(std::streamsize)std::min<std::uintmax_t>(size,sizeof(buffer));
            if(!source.read(buffer,count) || !staged.write(buffer,count))return L"Cannot stage file. Check free disk space.";
            size-=count;
        }
        staged.close();
        if(!staged)return L"Cannot finish staging the file.";
    }
    // A direct MP3 seek can start with an empty bit reservoir. Decode up
    // to one second of preroll, discarding it before the output interval.
    int preroll=std::min(job.start,1);
    wstring cmd=L"ffmpeg.exe -nostdin -v error -xerror -n -protocol_whitelist file -f "+format+
        L" -ss "+std::to_wstring(job.start-preroll)+L" -i source.media -ss "+std::to_wstring(preroll)+
        L" -t "+std::to_wstring(job.end-job.start)+
        L" -map 0:a:0 -vn -sn -dn -map_metadata -1 -map_metadata:s:a -1 -map_chapters -1"
        L" -ac 2 -ar 48000 -c:a flac -sample_fmt s16 clip.flac";
    PROCESS_INFORMATION pi{};
    if(!sandbox.launch(cmd,pi))return L"Could not start the isolated audio converter.";
    CloseHandle(pi.hThread);
    HANDLE handles[]={pi.hProcess,job.cancel};
    DWORD wait=WaitForMultipleObjects(2,handles,FALSE,120000);
    if(wait!=WAIT_OBJECT_0){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,INFINITE);}
    DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);
    if(wait==WAIT_OBJECT_0+1)return L"Cancelled.";
    if(wait!=WAIT_OBJECT_0 || code || !decode(sandbox.dir/L"clip.flac",job.clip,&job,job.story!=nullptr))
        return L"Cannot read the full interval. Check the end time and audio format.";
    return nullptr;
}
}
extern "C" DWORD WINAPI clip_convert(void *context){
    auto &job=*static_cast<ClipImport*>(context);
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    const wchar_t *error=L"Could not prepare this clip.";
    if(SUCCEEDED(hr)){
        try{error=scene_import::convert(job);}catch(...){}
        CoUninitialize();
    }
    if(error)lstrcpynW(job.error,error,200);
    return error?1:0;
}
extern "C" BOOL clip_library_load(const WCHAR *name,SceneClip *out){
    try{
        LocalStorageAccess access;
        return access.status==ERROR_SUCCESS && scene_import::decode(scene_import::file(name),*out);
    }catch(...){return FALSE;}
}
static bool story_digest(const SceneClip &clip,char hash[65]){
    BCRYPT_ALG_HANDLE alg=nullptr;
    unsigned char bytes[32];
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
    auto result=BCryptHash(alg,nullptr,0,(PUCHAR)clip.pcm,clip.frames*4,bytes,sizeof(bytes));
    BCryptCloseAlgorithmProvider(alg,0);
    if(result<0)return false;
    for(int i=0;i<32;++i)snprintf(hash+i*2,3,"%02x",(unsigned)bytes[i]);
    return true;
}
extern "C" int story_decode(const StoryTrack *t,SceneClip *out){
    try{
        LocalStorageAccess access;
        char hash[65];
        if(access.status!=ERROR_SUCCESS || !scene_import::decode(scene_import::file(t->name,true),*out,nullptr,true))return 0;
        if(out->frames==t->frames && story_digest(*out,hash) && !strcmp(hash,t->hash))return 1;
        free(out->pcm);*out={};
    }catch(...){}
    return 0;
}
extern "C" BOOL clip_library_save(const WCHAR *name,ClipImport *input){
    try{
        LocalStorageAccess access;
        auto path=scene_import::file(name,input->story!=nullptr);
        if(input->story){
            if(!clip_name_valid(name) || !story_digest(input->clip,input->story->hash))return FALSE;
            wcscpy(input->story->name,name);
            input->story->frames=input->clip.frames;
        }
        if(access.status!=ERROR_SUCCESS || path.empty() || !input->flac || !input->size)return FALSE;
        std::filesystem::create_directories(path.parent_path());
        if(!shield_plain_local(path.c_str()))return FALSE;
        HANDLE h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h==INVALID_HANDLE_VALUE)return FALSE;
        DWORD n=0;
        BOOL ok=WriteFile(h,input->flac,input->size,&n,nullptr) && n==input->size && FlushFileBuffers(h);
        CloseHandle(h);
        if(ok && input->story)ok=story_register(input->story);
        if(!ok)DeleteFileW(path.c_str());
        return ok;
    }catch(...){return FALSE;}
}
extern "C" void clip_library_list(HWND combo){
    try{
        LocalStorageAccess access;
        auto dir=scene_import::library();
        if(access.status!=ERROR_SUCCESS || dir.empty())return;
        std::error_code ec;
        for(auto &entry:std::filesystem::directory_iterator(dir,ec)){
            auto file=entry.path().filename().wstring();
            if(file.size()<=10 || file.size()>10+CLIP_NAME-1 || file.compare(0,5,L"clip-") ||
               file.compare(file.size()-5,5,L".flac"))continue;
            auto name=file.substr(5,file.size()-10);
            if(clip_name_valid(name.c_str()))SendMessageW(combo,CB_ADDSTRING,0,(LPARAM)name.c_str());
        }
    }catch(...){}
}
