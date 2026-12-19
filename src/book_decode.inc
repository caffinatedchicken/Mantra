// SPDX-License-Identifier: GPL-3.0-or-later
#include "book_index.h"
#include "book.h"
namespace local_book {
namespace fs=std::filesystem;
static const WCHAR key[]=L"Software\\MANTRA\\Audiobooks\\Resume";
struct Source {
    HANDLE handle=INVALID_HANDLE_VALUE;
    ~Source(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
};
static const wchar_t *prepare(BookPlayer &p,EncoderSandbox &sandbox,WCHAR *bookmark){
    fs::path path(p.path);
    auto ext=path.extension().wstring();
    if((_wcsicmp(ext.c_str(),L".m4b") && _wcsicmp(ext.c_str(),L".m4a")) ||
       !shield_plain_local(p.path))return L"Choose a local M4B or M4A. Network paths and links are blocked.";
    Source source;
    source.handle=CreateFileW(p.path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
        FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    BY_HANDLE_FILE_INFORMATION info{};
    if(source.handle==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(source.handle,&info) ||
       (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_DEVICE)))
        return L"Cannot open this local book.";
    uint64_t size=(uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
    if(!size || size>(uint64_t(16)<<30))return L"Choose a non-empty book up to 16 GB.";
    WCHAR module[MAX_PATH];
    DWORD n=GetModuleFileNameW(nullptr,module,MAX_PATH);
    if(!n || n>=MAX_PATH)return L"Player folder unavailable.";
    auto encoder=fs::path(module).parent_path()/L"ffmpeg.exe";
    if(!shield_plain_local(encoder.c_str()) || !sandbox.create() || !shield_plain_local(sandbox.dir.c_str()) ||
       !sandbox.stage(encoder,sandbox.dir/L"ffmpeg.exe"))return L"Offline sandbox or bundled FFmpeg unavailable.";
    // One temporary copy per open book, never one copy per chapter or seek.
    auto file=sandbox.dir/L"source.media";
    std::ofstream out(file,std::ios::binary);
    char buffer[65536];
    for(uint64_t left=size;left;){
        if(WaitForSingleObject(p.stop,0)!=WAIT_TIMEOUT)return nullptr;
        DWORD got=0;
        if(!ReadFile(source.handle,buffer,(DWORD)std::min<uint64_t>(left,sizeof(buffer)),&got,nullptr) ||
           !got || !out.write(buffer,got))return L"Cannot copy the book. Check local disk space.";
        left-=got;
    }
    out.close();
    if(!out)return L"Could not finish the temporary copy.";
    std::ifstream in(file,std::ios::binary);
    auto index=book_index::parse(in,size);
    if(!index.seconds)return L"Cannot read the book duration. Choose an unprotected M4B or M4A.";
    DWORD start=0,bytes=sizeof(start);
    if(info.nFileIndexLow || info.nFileIndexHigh){
        swprintf(bookmark,80,L"%08lx%08lx%08lx-%08lx%08lx-%08lx%08lx",info.dwVolumeSerialNumber,
            info.nFileIndexHigh,info.nFileIndexLow,info.ftLastWriteTime.dwHighDateTime,
            info.ftLastWriteTime.dwLowDateTime,info.nFileSizeHigh,info.nFileSizeLow);
        if(RegGetValueW(HKEY_CURRENT_USER,key,bookmark,RRF_RT_REG_DWORD,nullptr,&start,&bytes)!=ERROR_SUCCESS ||
           start>=index.seconds)start=0;
    }
    AcquireSRWLockExclusive(&p.lock);
    p.duration=index.seconds;p.position=p.target=start;
    p.count=index.count;memcpy(p.chapter,index.chapter,sizeof(index.chapter));
    p.state=BOOK_WAITING;
    ReleaseSRWLockExclusive(&p.lock);
    return nullptr;
}
static bool chunk(BookPlayer &p,EncoderSandbox &sandbox,unsigned start,SceneClip &clip){
    // Decode one second of preroll for accurate AAC seeking, then discard it.
    unsigned pre=start?1:0;
    wstring cmd=L"ffmpeg.exe -nostdin -v error -xerror -n -protocol_whitelist file -f mov -ss "+
        std::to_wstring(start-pre)+L" -i source.media -ss "+std::to_wstring(pre)+L" -t "+
        std::to_wstring(BOOK_CHUNK)+L" -map 0:a:0 -vn -sn -dn -map_metadata -1 -map_metadata:s:a -1"
        L" -map_chapters -1 -ac 2 -ar 48000 -c:a flac -sample_fmt s16 part.flac";
    auto file=sandbox.dir/L"part.flac";
    PROCESS_INFORMATION pi{};
    if(!sandbox.launch(cmd,pi))return false;
    CloseHandle(pi.hThread);
    HANDLE waits[]={p.stop,pi.hProcess};
    DWORD wait=WaitForMultipleObjects(2,waits,FALSE,60000);
    if(wait!=WAIT_OBJECT_0+1){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,INFINITE);}
    DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);
    bool ok=wait==WAIT_OBJECT_0+1 && !code && shield_plain_local(file.c_str()) && scene_import::decode(file,clip);
    return DeleteFileW(file.c_str()) && ok && clip.frames<=BOOK_CHUNK*CLIP_RATE;
}
static const WCHAR *produce(BookPlayer &p,EncoderSandbox &sandbox){
    HANDLE waits[]={p.stop,p.wake};
    unsigned serial=0,start=0;
    for(;;){
        if(WaitForSingleObject(p.stop,0)!=WAIT_TIMEOUT)return nullptr;
        AcquireSRWLockShared(&p.lock);
        if(serial!=p.revision){serial=p.revision;start=p.target;}
        bool wait=p.next.pcm || start>=p.duration;
        ReleaseSRWLockShared(&p.lock);
        if(wait){
            if(WaitForMultipleObjects(2,waits,FALSE,INFINITE)!=WAIT_OBJECT_0+1)return nullptr;
            continue;
        }
        SceneClip part{};
        bool ok=chunk(p,sandbox,start,part);
        bool last=start+BOOK_CHUNK>=p.duration;
        if(!last && part.frames!=BOOK_CHUNK*CLIP_RATE)ok=false;
        AcquireSRWLockExclusive(&p.lock);
        bool current=serial==p.revision;
        if(current && ok){
            p.next=part;p.last=last;part.pcm=nullptr;
            start+=BOOK_CHUNK;
        }
        ReleaseSRWLockExclusive(&p.lock);
        free(part.pcm);
        if(current && !ok)return L"Cannot decode this section. Check the book format or disk space.";
    }
}
static const WCHAR *run(BookPlayer &p){
    LocalStorageAccess access;
    if(access.status!=ERROR_SUCCESS)return L"ChickenShield settings unavailable.";
    wstring reason;
    EncoderSandbox sandbox(reason);
    WCHAR bookmark[80]={};
    auto error=prepare(p,sandbox,bookmark);
    if(error || WaitForSingleObject(p.stop,0)!=WAIT_TIMEOUT)return error;
    HANDLE output=CreateThread(nullptr,0,book_render,&p,0,nullptr);
    if(!output)return L"Cannot start shared audio.";
    try{error=produce(p,sandbox);}catch(...){error=L"Cannot prepare this book.";}
    bool cancelled=WaitForSingleObject(p.stop,0)==WAIT_OBJECT_0;
    SetEvent(p.stop);
    WaitForSingleObject(output,INFINITE);CloseHandle(output);
    AcquireSRWLockExclusive(&p.lock);
    free(p.next.pcm);p.next={};
    ReleaseSRWLockExclusive(&p.lock);
    if(*bookmark){
        DWORD at=p.position;
        if(p.state==BOOK_FINISHED)RegDeleteKeyValueW(HKEY_CURRENT_USER,key,bookmark);
        else if(p.state==BOOK_PLAYING || at)RegSetKeyValueW(HKEY_CURRENT_USER,key,bookmark,REG_DWORD,&at,sizeof(at));
    }
    return cancelled?nullptr:error;
}
}
extern "C" DWORD WINAPI book_decode(void *context){
    auto &p=*static_cast<BookPlayer*>(context);
    HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    const WCHAR *error=L"Could not open this book.";
    if(SUCCEEDED(hr)){
        try{error=local_book::run(p);}catch(...){}
        CoUninitialize();
    }
    if(error){
        AcquireSRWLockExclusive(&p.lock);
        p.failure=error;p.state=BOOK_ERROR;
        ReleaseSRWLockExclusive(&p.lock);
    }
    return 0;
}
