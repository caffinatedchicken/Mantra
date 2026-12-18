// SPDX-License-Identifier: GPL-3.0-or-later
#include "cache_progress.h"
#include <thread>
static bool audio_prefix(const unsigned char *data,bool mp3){
    if(!mp3)return memcmp(data,"fLaC",4)==0;
    return memcmp(data,"ID3",3)==0 ||
        (data[0]==0xff && (data[1]&0xe0)==0xe0 && (data[1]&6)==2 &&
         (data[1]&0x18)!=8 && (data[2]&0xf0)!=0xf0 && (data[2]&0x0c)!=0x0c);
}
struct CachedInput{
    // The file handle can outlive the download and its directory lock.
    std::shared_ptr<LocalStorageAccess> storage;
    HANDLE file=INVALID_HANDLE_VALUE;
    std::shared_ptr<Bytes> ram;
    uint64_t length=0,pos=0;
    CacheProgress progress;
    std::thread worker;
    std::atomic<bool> closing{false};
    HANDLE stop=nullptr;
    bool stopped()const{return closing || WaitForSingleObject(stop,0)==WAIT_OBJECT_0;}
    ~CachedInput(){closing=true;if(worker.joinable())worker.join();if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    bool active()const{return ram || file!=INVALID_HANDLE_VALUE;}
    bool open(const fs::path &path){
        if(!storage || !storage->allows(path))return false;
        file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        LARGE_INTEGER n;if(file!=INVALID_HANDLE_VALUE && GetFileSizeEx(file,&n) && n.QuadPart>=4){length=n.QuadPart;return true;}
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);file=INVALID_HANDLE_VALUE;return false;
    }
    size_t read(void *out,size_t n){
        n=(size_t)std::min<uint64_t>(length-pos,n);
        if(worker.joinable() && n)n=progress.readable(pos,n,[this]{return stopped();});
        if(ram){if(n)memcpy(out,ram->data()+pos,n);}
        else{DWORD got=0;if(!ReadFile(file,out,(DWORD)std::min<size_t>(n,MAXDWORD),&got,nullptr))return 0;n=got;}
        pos+=n;return n;
    }
    bool seek(int off,int origin){
        int64_t target=(origin==0?0:origin==1?(int64_t)pos:(int64_t)length)+off;
        if(target<0 || (uint64_t)target>length)return false;
        if(!ram){LARGE_INTEGER to;to.QuadPart=target;if(!SetFilePointerEx(file,to,nullptr,FILE_BEGIN))return false;}
        pos=target;return true;
    }
};
struct DiskFill{
    fs::path dir,partial;
    HANDLE writer=INVALID_HANDLE_VALUE;
    void close_writer(){if(writer!=INVALID_HANDLE_VALUE){CloseHandle(writer);writer=INVALID_HANDLE_VALUE;}}
    std::unique_ptr<DiskLock> lock;
    ~DiskFill(){
        close_writer();
        if(!lock || !*lock)return;
        std::error_code ec;if(!partial.empty())fs::remove(partial,ec);
        std::lock_guard<std::mutex> g(cache_guard);
        if(clear_after_fill){trim_disk(dir,0,0);clear_after_fill=false;}
        filling_disk.clear();
    }
};
static bool prepare_cache(Query &q,HANDLE stop,CachedInput &in,std::unique_ptr<Request> &request,bool mp3){
    init_cache();Options o;uint64_t generation;
    auto id=cache_hash(q.key,mp3?"mp3:"+q.song_id:q.song_id);if(!digest(id))return false;
    std::string album;
    {std::lock_guard<std::mutex> g(quality_lock);auto it=track_albums.find({q.key,q.song_id});
     if(it!=track_albums.end())album=it->second;}
    Entry entry{album.empty()?id:cache_hash(q.key,album),id,0,0,mp3};
    if(!digest(entry.album))return false;
    auto disk=std::make_shared<DiskFill>();
    {
        std::lock_guard<std::mutex> g(cache_guard);o=options;generation=epoch;
        if(o.ram){
            auto it=memory_tracks.find(id);if(it!=memory_tracks.end()){
                in.ram=it->second.second;in.length=in.ram->size();buffered=100;playback_link=LINK_CACHE;return true;
            }
        }else{
            disk->dir=cache_dir(o);disk->lock=std::make_unique<DiskLock>(disk->dir);
            if(!*disk->lock)return false;
            in.storage=disk->lock->access;
            filling_disk=disk->dir;
            std::error_code ec;
            for(auto &e:disk_rows(disk->dir,ec))if(e.id==id && in.open(filename(disk->dir,e))){buffered=100;playback_link=LINK_CACHE;return true;}
        }
    }
    request=std::make_unique<Request>();if(!open_audio_request(q,*request)){request.reset();return false;}
    if(request->length<42 || (uint64_t)request->length>o.mib*MiB)return false;
    uint64_t size=(uint64_t)request->length;
    auto bytes=std::shared_ptr<Bytes>();
    if(o.ram){
        std::lock_guard<std::mutex> g(cache_guard);trim_memory(o.mib*MiB,size);
        try{bytes=std::make_shared<Bytes>((size_t)size);}catch(const std::bad_alloc&){return false;}
    }else{
        if(!trim_disk(disk->dir,o.mib*MiB,size))return false;
        auto partial=filename(disk->dir,entry);partial.replace_extension(".partial");
        if(!in.storage->allows(partial))return false;
        disk->partial=partial;
        const DWORD share=FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE;
        disk->writer=CreateFileW(disk->partial.c_str(),GENERIC_WRITE,share,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(disk->writer==INVALID_HANDLE_VALUE)return false;
        in.file=CreateFileW(disk->partial.c_str(),GENERIC_READ,share,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(in.file==INVALID_HANDLE_VALUE)return false;
    }
    in.length=size;
    in.stop=stop;
    in.ram=bytes;
    buffered=0;
    try{
        in.worker=std::thread([&in,disk,bytes,entry,size,generation,source=std::move(request)]() mutable {
            bool proxyInterrupted=false;
            uint64_t total=0;
            BYTE block[65536],prefix[4]={};
            while(total<size && !in.stopped()){
                DWORD got=0;
                DWORD want=(DWORD)std::min<uint64_t>(sizeof(block),size-total);
                if(!source->read(block,want,&got) || !got){proxyInterrupted=source->proxy;break;}
                if(total<4){
                    memcpy(prefix+total,block,std::min<uint64_t>(4-total,got));
                    if(total+got>=4 && !audio_prefix(prefix,entry.mp3))break;
                }
                if(bytes)memcpy(bytes->data()+total,block,got);
                else{
                    DWORD written=0;
                    if(!WriteFile(disk->writer,block,got,&written,nullptr) || written!=got)break;
                }
                total+=got;
                in.progress.publish(total);
                buffered=(int)(100*total/size);
            }
            if(total==size){
                playback_link=LINK_CACHE;
                std::lock_guard<std::mutex> g(cache_guard);
                if(generation==epoch){
                    if(bytes){
                        entry.size=size;entry.age=++sequence;memory_tracks[entry.id]={entry,bytes};
                    }else{
                        disk->close_writer();
                        auto path=filename(disk->dir,entry);
                        if(MoveFileExW(disk->partial.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))
                            disk->partial.clear();
                    }
                }
            }else{buffered=-1;if(!in.stopped())playback_link=proxyInterrupted?LINK_PROXY_FAILED:LINK_FAILED;}
            in.progress.publish(total,true);
        });
    }catch(const std::system_error&){
        if(in.file!=INVALID_HANDLE_VALUE){CloseHandle(in.file);in.file=INVALID_HANDLE_VALUE;}
        in.ram.reset();buffered=-1;return false;
    }
    return true;
}
