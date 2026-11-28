// SPDX-License-Identifier: GPL-3.0-or-later
struct CachedInput{
    HANDLE file=INVALID_HANDLE_VALUE;
    std::shared_ptr<Bytes> ram;
    uint64_t length=0,pos=0;
    ~CachedInput(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    bool active()const{return ram || file!=INVALID_HANDLE_VALUE;}
    bool open(const fs::path &path){
        file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        LARGE_INTEGER n;if(file!=INVALID_HANDLE_VALUE && GetFileSizeEx(file,&n) && n.QuadPart>=4){length=n.QuadPart;return true;}
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);file=INVALID_HANDLE_VALUE;return false;
    }
    size_t read(void *out,size_t n){
        n=(size_t)std::min<uint64_t>(length-pos,n);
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
    std::unique_ptr<DiskLock> lock;
    ~DiskFill(){
        if(!lock || !*lock)return;
        std::error_code ec;if(!partial.empty())fs::remove(partial,ec);
        std::lock_guard<std::mutex> g(cache_guard);
        if(clear_after_fill){trim_disk(dir,0,0);clear_after_fill=false;}
        filling_disk.clear();
    }
};
static bool prepare_cache(Query &q,HANDLE stop,CachedInput &in,std::unique_ptr<Request> &request){
    init_cache();Options o;uint64_t generation;
    auto id=cache_hash(q.key,q.song_id);if(!digest(id))return false;
    std::string album;
    {std::lock_guard<std::mutex> g(quality_lock);auto it=track_albums.find({q.key,q.song_id});
     if(it!=track_albums.end())album=it->second;}
    Entry entry{album.empty()?id:cache_hash(q.key,album),id,0,0};
    if(!digest(entry.album))return false;
    DiskFill disk;
    {
        std::lock_guard<std::mutex> g(cache_guard);o=options;generation=epoch;
        if(o.ram){
            auto it=memory_tracks.find(id);if(it!=memory_tracks.end()){
                in.ram=it->second.second;in.length=in.ram->size();buffered=100;return true;
            }
        }else{
            disk.dir=cache_dir(o);disk.lock=std::make_unique<DiskLock>(disk.dir);
            if(!*disk.lock)return false;
            filling_disk=disk.dir;
            std::error_code ec;
            for(auto &e:disk_rows(disk.dir,ec))if(e.id==id && in.open(filename(disk.dir,e))){buffered=100;return true;}
        }
    }
    request=std::make_unique<Request>();if(!open_request(q,*request)){request.reset();return false;}
    wchar_t len[32]={};DWORD cb=sizeof(len);
    if(!WinHttpQueryHeaders(request->req.h,WINHTTP_QUERY_CONTENT_LENGTH,nullptr,len,&cb,nullptr))return false;
    wchar_t *end;uint64_t size=wcstoull(len,&end,10);
    if(*end || size<42 || size>o.mib*MiB)return false;
    auto bytes=std::shared_ptr<Bytes>();std::ofstream out;
    if(o.ram){
        std::lock_guard<std::mutex> g(cache_guard);trim_memory(o.mib*MiB,size);
        try{bytes=std::make_shared<Bytes>((size_t)size);}catch(const std::bad_alloc&){return false;}
    }else{
        if(!trim_disk(disk.dir,o.mib*MiB,size))return false;
        disk.partial=filename(disk.dir,entry);disk.partial.replace_extension(".partial");
        out.open(disk.partial,std::ios::binary|std::ios::trunc);if(!out)return false;
    }
    buffered=0;uint64_t total=0;BYTE block[65536],signature[4]={};
    while(total<size && WaitForSingleObject(stop,0)!=WAIT_OBJECT_0){
        DWORD got=0;auto want=(DWORD)std::min<uint64_t>(sizeof(block),size-total);
        if(!WinHttpReadData(request->req.h,block,want,&got) || !got)break;
        if(total<4)memcpy(signature+total,block,std::min<size_t>(4-total,got));
        if(bytes)memcpy(bytes->data()+total,block,got);
        else if(!out.write((char*)block,got))break;
        total+=got;buffered=(int)(100*total/size);
    }
    request.reset(); // A short transfer must restart from byte zero on fallback.
    if(total!=size || memcmp(signature,"fLaC",4)){buffered=-1;return false;}
    std::lock_guard<std::mutex> g(cache_guard);
    if(bytes){
        in.ram=bytes;in.length=size;
        if(generation==epoch){entry.size=size;entry.age=++sequence;memory_tracks[id]={entry,bytes};}
    }else{
        out.close();if(!out)return false;
        auto path=filename(disk.dir,entry);
        if(generation!=epoch)return in.open(disk.partial);
        if(!MoveFileExW(disk.partial.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return false;
        disk.partial.clear();if(!in.open(path))return false;
    }
    buffered=100;return true;
}
