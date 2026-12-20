// SPDX-License-Identifier: GPL-3.0-or-later
#include "book_index.h"
#include "book.h"
#include "book_store.h"
#include "book_chapters.h"
#include "book_tempo.h"
namespace local_book {
namespace fs=std::filesystem;
struct Source {
    HANDLE handle=INVALID_HANDLE_VALUE;
    ~Source(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
};
static bool execute(BookPlayer &p,EncoderSandbox &sandbox,wstring cmd){
    PROCESS_INFORMATION pi{};
    if(!sandbox.launch(cmd,pi))return false;
    CloseHandle(pi.hThread);
    HANDLE waits[]={p.stop,pi.hProcess};
    DWORD wait=WaitForMultipleObjects(2,waits,FALSE,60000);
    if(wait!=WAIT_OBJECT_0+1){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,INFINITE);}
    DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);
    return wait==WAIT_OBJECT_0+1 && !code;
}
static std::vector<book_index::Chapter> read_chapters(BookPlayer &p,EncoderSandbox &sandbox,unsigned duration){
    auto file=sandbox.dir/L"chapters.txt";
    if(!execute(p,sandbox,L"ffmpeg.exe -nostdin -v error -n -protocol_whitelist file -f mov -i source.media "
        L"-map_chapters 0 -f ffmetadata chapters.txt") || !shield_plain_local(file.c_str()))return {};
    std::ifstream in(file,std::ios::binary|std::ios::ate);
    std::streamoff length=in.tellg();
    if(length<=0 || length>1024*1024)return {};
    string data((size_t)length,0);
    if(!in.seekg(0) || !in.read(data.data(),length))return {};
    in.close();DeleteFileW(file.c_str());
    return book_index::chapters(data,duration);
}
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
    auto chapters=read_chapters(p,sandbox,index.duration);
    DWORD start=0;
    if(info.nFileIndexLow || info.nFileIndexHigh){
        swprintf(bookmark,80,L"%08lx%08lx%08lx-%08lx%08lx-%08lx%08lx",info.dwVolumeSerialNumber,
            info.nFileIndexHigh,info.nFileIndexLow,info.ftLastWriteTime.dwHighDateTime,
            info.ftLastWriteTime.dwLowDateTime,info.nFileSizeHigh,info.nFileSizeLow);
        start=book_load_position(bookmark);
    }
    AcquireSRWLockExclusive(&p.lock);
    wcscpy(p.identity,bookmark);
    p.duration=index.duration;p.position=p.target=book_resume(start,index.duration,p.rewind_seconds);
    p.count=index.count;memcpy(p.chapter,index.chapter,sizeof(index.chapter));
    if(!chapters.empty()){
        p.count=(unsigned)chapters.size();
        for(unsigned i=0;i<p.count;i++){
            p.chapter[i]=chapters[i].ms;
            WCHAR name[514];
            if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,chapters[i].title.c_str(),-1,name,514)){
                wcsncpy(p.title[i],name,BOOK_TITLE-1);
                if(p.title[i][BOOK_TITLE-2]>=0xd800 && p.title[i][BOOK_TITLE-2]<=0xdbff)p.title[i][BOOK_TITLE-2]=0;
            }
        }
    }
    p.state=BOOK_WAITING;
    ReleaseSRWLockExclusive(&p.lock);
    return nullptr;
}
static bool chunk(BookPlayer &p,EncoderSandbox &sandbox,unsigned start,SceneClip &clip){
    // Decode one second of preroll for accurate AAC seeking, then discard it.
    unsigned pre=start>=1000?1:0;
    WCHAR time[32];
    swprintf(time,32,L"%u.%03u",start/1000-pre,start%1000);
    wstring cmd=L"ffmpeg.exe -nostdin -v error -xerror -n -protocol_whitelist file -f mov -ss "+
        wstring(time)+L" -i source.media -ss "+std::to_wstring(pre)+L" -t "+
        std::to_wstring(BOOK_CHUNK)+L" -map 0:a:0 -vn -sn -dn -map_metadata -1 -map_metadata:s:a -1"
        L" -map_chapters -1 -ac 2 -ar 48000 -c:a flac -sample_fmt s16 part.flac";
    auto file=sandbox.dir/L"part.flac";
    bool ok=execute(p,sandbox,cmd) && shield_plain_local(file.c_str()) && scene_import::decode(file,clip);
    return DeleteFileW(file.c_str()) && ok && clip.frames<=BOOK_CHUNK*CLIP_RATE;
}
static const WCHAR *produce(BookPlayer &p,EncoderSandbox &sandbox){
    HANDLE waits[]={p.stop,p.wake};
    unsigned serial=0,start=0;
    BookTempo tempo;
    bool first=true;
    for(;;){
        if(WaitForSingleObject(p.stop,0)!=WAIT_TIMEOUT)return nullptr;
        AcquireSRWLockShared(&p.lock);
        if(serial!=p.revision){serial=p.revision;start=p.target;first=true;}
        unsigned speed=p.speed;
        bool wait=p.next.pcm || start>=p.duration;
        ReleaseSRWLockShared(&p.lock);
        if(wait){
            if(WaitForMultipleObjects(2,waits,FALSE,INFINITE)!=WAIT_OBJECT_0+1)return nullptr;
            continue;
        }
        SceneClip part{};
        bool ok=chunk(p,sandbox,start,part);
        bool last=start+BOOK_CHUNK*1000>=p.duration;
        if(!last && part.frames!=BOOK_CHUNK*CLIP_RATE)ok=false;
        if(ok){
            try{ok=tempo.process(part,speed,first,last);}
            catch(...){free(part.pcm);throw;}
        }
        AcquireSRWLockExclusive(&p.lock);
        bool current=serial==p.revision;
        if(current && ok){
            p.next=part;p.last=last;part.pcm=nullptr;
            start+=BOOK_CHUNK*1000;first=false;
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
