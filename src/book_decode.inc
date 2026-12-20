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
// Caller holds p.lock while committing the duration and chapter list.
static void publish(BookPlayer &p,const std::vector<book_index::Chapter> &chapters){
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
}
static const WCHAR *prepareStream(BookPlayer &p,shelf::Worker &worker){
    std::vector<book_index::Chapter> chapters;
    if(auto error=worker.prepareStream(chapters))return error;
    auto &j=worker.link.journal;
    AcquireSRWLockExclusive(&p.lock);
    wcscpy(p.identity,p.stream);
    p.duration=worker.link.ed.duration;
    p.position=p.target=j.local.finished?0:std::min(j.local.ms,p.duration-100);
    publish(p,chapters);
    return nullptr;
}
static const wchar_t *prepare(BookPlayer &p,EncoderSandbox &sandbox,WCHAR *bookmark,shelf::Worker &worker){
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
    DWORD start=book_identity(&info,bookmark)?book_load_position(bookmark):0;
    worker.attach(bookmark,index.duration);
    AcquireSRWLockExclusive(&p.lock);
    wcscpy(p.identity,bookmark);
    p.duration=index.duration;p.position=p.target=book_resume(start,index.duration,p.rewind_seconds);
    p.count=index.count;memcpy(p.chapter,index.chapter,sizeof(index.chapter));
    publish(p,chapters);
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
// Keep at most two segments in the offline worker at once. There is no HLS
// protocol in the decoder and no server text, token or URL in its command.
static const WCHAR *streamChunk(BookPlayer &p,EncoderSandbox &sandbox,shelf::Worker &worker,
        unsigned start,unsigned revision,unsigned &end,SceneClip &clip){
    unsigned first=start/shelf::segmentMs;
    unsigned beyond=std::min(first+2,shelf::segments(p.duration));
    end=std::min(p.duration,beyond*shelf::segmentMs);
    auto audio=sandbox.dir/L"segment.media",part=sandbox.dir/L"part.flac";
    if(!shield_plain_local(audio.c_str()) || !shield_plain_local(part.c_str()))return L"Stream storage blocked.";
    struct Cleanup{
        const fs::path &audio,&part;
        ~Cleanup(){DeleteFileW(audio.c_str());DeleteFileW(part.c_str());}
    } cleanup{audio,part};
    string parts[2];
    if(auto error=worker.fetchAudio(first,beyond,revision,parts))return error;
    std::ofstream out(audio,std::ios::binary);
    for(unsigned i=0;i<beyond-first;i++){
        if(!out.write(parts[i].data(),parts[i].size()))return L"Cannot buffer audio. Check local disk space.";
    }
    out.close();
    if(!out)return L"Cannot finish the audio buffer.";
    WCHAR offset[32];
    unsigned skip=start%shelf::segmentMs;
    swprintf(offset,32,L"%u.%03u",skip/1000,skip%1000);
    wstring cmd=L"ffmpeg.exe -nostdin -v error -xerror -n -protocol_whitelist file -f mpegts -i segment.media -ss "+
        wstring(offset)+L" -t 13 -map 0:a:0 -vn -sn -dn -map_metadata -1 -map_metadata:s:a -1 "
        L"-map_chapters -1 -ac 2 -ar 48000 -c:a flac -sample_fmt s16 part.flac";
    if(!execute(p,sandbox,cmd) || !scene_import::decode(part,clip) ||
       std::abs((int)(clip.frames*1000ULL/CLIP_RATE)-(int)(end-start))>500)
        return L"Cannot decode this stream. Check the Audiobookshelf transcoder or use a local copy.";
    return nullptr;
}
static const WCHAR *produce(BookPlayer &p,EncoderSandbox &sandbox,shelf::Worker &worker){
    HANDLE waits[]={p.stop,p.wake};
    unsigned serial=0,start=0;
    BookTempo tempo;
    bool first=true;
    for(;;){
        if(WaitForSingleObject(p.stop,0)!=WAIT_TIMEOUT)return nullptr;
        AcquireSRWLockShared(&p.lock);
        if(serial!=p.revision){serial=p.revision;start=p.target;first=true;}
        unsigned speed=p.speed;
        bool streaming=p.stream[0]!=0;
        bool wait=p.next.pcm || start>=p.duration || (streaming && (p.hold || p.paused));
        bool unavailable=streaming && !p.hold && (p.shelf==SHELF_CHANGED || p.shelf==SHELF_STORAGE || p.shelf==SHELF_LOCKED);
        ReleaseSRWLockShared(&p.lock);
        if(unavailable)return L"Stream stopped. Check the book, Egg Vault and local sync storage.";
        if(wait){
            if(WaitForMultipleObjects(2,waits,FALSE,INFINITE)!=WAIT_OBJECT_0+1)return nullptr;
            continue;
        }
        SceneClip part{};
        unsigned end=start+BOOK_CHUNK*1000;
        const WCHAR *failure=streaming?streamChunk(p,sandbox,worker,start,serial,end,part):nullptr;
        bool ok=streaming?!failure:chunk(p,sandbox,start,part);
        bool last=end>=p.duration;
        if(!streaming && !last && part.frames!=BOOK_CHUNK*CLIP_RATE)ok=false;
        if(ok){
            try{ok=tempo.process(part,speed,first,last);}
            catch(...){free(part.pcm);throw;}
        }
        AcquireSRWLockExclusive(&p.lock);
        p.waitingSegment=0;
        bool current=serial==p.revision && !(streaming && failure && (p.paused || p.hold));
        if(current && ok){
            p.next=part;p.last=last;part.pcm=nullptr;
            start=end;first=false;
        }
        ReleaseSRWLockExclusive(&p.lock);
        free(part.pcm);
        if(current && !ok)return failure?failure:L"Cannot decode this section. Check the book format or disk space.";
    }
}
static const WCHAR *run(BookPlayer &p){
    LocalStorageAccess access;
    if(access.status!=ERROR_SUCCESS)return L"ChickenShield settings unavailable.";
    wstring reason;
    EncoderSandbox sandbox(reason);
    WCHAR bookmark[80]={};
    shelf::Worker worker(p);
    WCHAR module[MAX_PATH];
    DWORD n=GetModuleFileNameW(nullptr,module,MAX_PATH);
    if(!n || n>=MAX_PATH)return L"Player folder unavailable.";
    auto encoder=fs::path(module).parent_path()/L"ffmpeg.exe";
    if(!shield_plain_local(encoder.c_str()) || !sandbox.create() || !shield_plain_local(sandbox.dir.c_str()) ||
       !sandbox.stage(encoder,sandbox.dir/L"ffmpeg.exe"))return L"Offline sandbox or bundled FFmpeg unavailable.";
    auto error=p.stream[0]?prepareStream(p,worker):prepare(p,sandbox,bookmark,worker);
    if(error || WaitForSingleObject(p.stop,0)!=WAIT_TIMEOUT)return error;
    worker.start();
    HANDLE output=CreateThread(nullptr,0,book_render,&p,0,nullptr);
    if(!output)return L"Cannot start shared audio.";
    try{error=produce(p,sandbox,worker);}catch(...){error=L"Cannot prepare this book.";}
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
