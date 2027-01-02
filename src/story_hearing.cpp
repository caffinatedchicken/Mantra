// SPDX-License-Identifier: GPL-3.0-or-later
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <bcrypt.h>
#include <filesystem>
#include <atomic>
#include <mutex>
#include <memory>
#include <chrono>
#include <iomanip>
#include <functional>
#include "shield_storage.h"
#include "forge_isolation.h"
#include "book_index.h"
#include "book_store.h"
#include "story_hearing_api.h"
#include "story_hearing_store.h"
namespace fs=std::filesystem;
namespace {
std::mutex lock;
HearingStatus status{};
HearingConfig config{};
struct Snapshot {
    WCHAR identity[80]{};
    unsigned duration=0;
    HearingPreview info{};
    std::vector<StoryProposal> proposals;
    bool matches(const WCHAR*id,unsigned ms)const{return info.revision&&duration==ms&&!wcscmp(id,identity);}
};
Snapshot active_preview, saved_preview;
uint64_t revision=0,restore_generation=0;
HANDLE restore_thread=nullptr;
WCHAR restore_identity[80]{};
unsigned restore_duration=0;
bool restore_running=false;
void snapshot(Snapshot&dst,const WCHAR*id,unsigned duration,hearing::Preview&&p){
    wcscpy(dst.identity,id);dst.duration=duration;
    dst.info={++revision,p.done,p.total,p.analysed,p.ready,p.waiting,p.segments,p.dropped,0,p.brain_on,p.brain_pending};
    dst.proposals=std::move(p.proposals);
}
Snapshot* current_preview(const WCHAR*id,unsigned duration){
    if(active_preview.matches(id,duration))return &active_preview;
    if(saved_preview.matches(id,duration))return &saved_preview;
    return nullptr;
}
HANDLE thread=nullptr;
std::atomic<bool> cancel{false},pause{false};
using Clock=std::chrono::steady_clock;
Clock::time_point job_began;
void message(const wchar_t*s){std::lock_guard<std::mutex> g(lock);wcsncpy(status.status,s,239);status.status[239]=0;}
bool wait_ready(){while(pause&&!cancel)Sleep(100);return !cancel;}
std::string utf(const wchar_t*s){
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,-1,nullptr,0,nullptr,nullptr);
    if(n<=1)return {};std::string r(n,0);if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,-1,r.data(),n,nullptr,nullptr))return {};r.pop_back();return r;
}
std::string key(const wchar_t*id,unsigned duration){return utf(id)+"/"+std::to_string(duration);}
bool database(hearing::Store&db){
    WCHAR home[MAX_PATH];if(FAILED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA,nullptr,0,home)))return false;
    auto folder=fs::path(home)/L"MANTRA",path=folder/L"soundtracks.sqlite3";
    if(!shield_plain_local(path.c_str()))return false;fs::create_directories(folder);
    return shield_plain_local(path.c_str())&&db.open(path.u8string());
}
struct Handle{HANDLE h=nullptr;~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}};
struct Hash{
    BCRYPT_ALG_HANDLE alg=nullptr;BCRYPT_HASH_HANDLE hash=nullptr;std::vector<BYTE> buffer;
    ~Hash(){if(hash)BCryptDestroyHash(hash);if(alg)BCryptCloseAlgorithmProvider(alg,0);}
    bool init(){DWORD n=0,got=0;
        if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0||
            BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,(PUCHAR)&n,sizeof(n),&got,0)<0||!n||n>65536)return false;
        buffer.resize(n);return BCryptCreateHash(alg,&hash,buffer.data(),n,nullptr,0,0)>=0;}
    bool add(BYTE*p,DWORD n){return BCryptHashData(hash,p,n,0)>=0;}
    bool finish(std::string&s){BYTE digest[32];if(BCryptFinishHash(hash,digest,32,0)<0)return false;const char*h="0123456789abcdef";for(auto c:digest){s+=h[c>>4];s+=h[c&15];}return true;}
};
bool copy(const fs::path&from,const fs::path&to,uint64_t limit,uint64_t&size,std::string*sha,WCHAR*identity=nullptr){
    if(!shield_plain_local(from.c_str())||!shield_plain_local(to.c_str()))return false;
    Handle file{CreateFileW(from.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN|FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    BY_HANDLE_FILE_INFORMATION info{};
    if(file.h==INVALID_HANDLE_VALUE||GetFileType(file.h)!=FILE_TYPE_DISK||!GetFileInformationByHandle(file.h,&info)||
        (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_DEVICE)))return false;
    size=(uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
    if(!size||size>limit||(identity&&!book_identity(&info,identity)))return false;
    Hash hash;if(sha&&!hash.init())return false;
    std::ofstream out(to,std::ios::binary);BYTE buffer[65536];
    for(uint64_t left=size;left;){if(!wait_ready())return false;DWORD got=0;
        if(!ReadFile(file.h,buffer,(DWORD)std::min<uint64_t>(left,sizeof(buffer)),&got,nullptr)||!got||
            !out.write((char*)buffer,got)||(sha&&!hash.add(buffer,got)))return false;left-=got;}
    out.close();return bool(out)&&(!sha||hash.finish(*sha));
}
std::wstring time_arg(unsigned ms){WCHAR s[32];swprintf(s,32,L"%u.%03u",ms/1000,ms%1000);return s;}
struct Cleanup{OfflineSandbox &sandbox;~Cleanup(){std::error_code e;if(!sandbox.dir.empty())for(fs::directory_iterator it(sandbox.dir,e),end;!e&&it!=end;it.increment(e)){fs::remove(it->path(),e);}}};
// Cancel terminates the child within the polling interval. Pause stops the current
// child and retries only the unfinished chunk, never committing a partial result.
int run(OfflineSandbox&box,std::wstring cmd,bool speech,bool brain=false,const std::function<void()>& progress={}){
    Handle job{CreateJobObjectW(nullptr,nullptr)};if(!job.h)return -1;
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim{};
    lim.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE|JOB_OBJECT_LIMIT_PROCESS_MEMORY;
    lim.ProcessMemoryLimit=size_t(4)*1024*1024*1024;
    if(!SetInformationJobObject(job.h,JobObjectExtendedLimitInformation,&lim,sizeof(lim)))return -1;
    PROCESS_INFORMATION pi{};
    if(!box.launch(cmd,pi,job.h,nullptr,speech,brain))return -1;
    Handle proc{pi.hProcess},initial{pi.hThread};
    for(;;){
        DWORD w=WaitForSingleObject(proc.h,100);
        if(progress)progress();
        if(w==WAIT_OBJECT_0){DWORD code=5;GetExitCodeProcess(proc.h,&code);return code>5?-1:int(code);}
        if(cancel||pause||w!=WAIT_TIMEOUT){TerminateJobObject(job.h,1);WaitForSingleObject(proc.h,INFINITE);if(progress)progress();return cancel?-1:pause?-2:-1;}
    }
}
bool read_small(const fs::path&p,std::string&data,size_t limit){
    if(!shield_plain_local(p.c_str()))return false;std::ifstream in(p,std::ios::binary|std::ios::ate);auto n=in.tellg();
    if(n<0||uint64_t(n)>limit)return false;data.resize((size_t)n);in.seekg(0);return data.empty()||bool(in.read(data.data(),n));
}
void remove_output(OfflineSandbox&box){for(auto n:{L"speech.wav",L"result.tsv",L"result.count"})DeleteFileW((box.dir/n).c_str());}
bool brain_phase(OfflineSandbox&box,hearing::Store&db,const std::string&k,const hearing::Prefix&prefix,
                 const std::vector<hearing::Chunk>&plan,const std::function<bool()>&publish){
    hearing::Preview result;
    if(!hearing::preview(prefix,plan,config.duration,result))return false;
    auto speech=prefix.speech;
    std::stable_sort(speech.begin(),speech.end(),[](auto&a,auto&b){return a.start<b.start;});
    hearing::filter(speech);
    for(;;){
        if(!wait_ready())return false;
        std::vector<StoryProposal> pending;
        for(auto&p:result.proposals){
            int v;if(!db.brain_get(k,p,v))return false;if(!v)pending.push_back(p);
        }
        // Every invocation uses a fresh batch of only the remaining questions.
        // On pause/cancel the parent commits the already completed atomic results.
        for(unsigned i=0;i<pending.size();++i){
            if(!wait_ready())return false;
            auto p=pending[i];
            auto body=brain::prompt(p.place,p.ms,brain::passage(speech,p.ms,result.analysed));
            std::ofstream out(box.dir/(L"question"+std::to_wstring(i)+L".txt"),std::ios::binary);
            if(!out.write(body.data(),body.size()))return false;
            out.close();if(!out)return false;
        }
        unsigned next=0;bool ok=true;
        auto consume=[&](){
            while(ok&&next<pending.size()){
                std::string body;
                if(!read_small(box.dir/(L"verdict"+std::to_wstring(next)+L".txt"),body,64))break;
                if(!db.brain_save(k,pending[next],brain::verdict(body))){ok=false;break;}
                ++next;
                if(!publish()){ok=false;break;}
                auto line=L"Brain: "+std::to_wstring(result.proposals.size()-pending.size()+next)+L"/"+std::to_wstring(result.proposals.size())+L" questions reviewed locally";
                message(line.c_str());
            }
        };
        message(L"Brain: reading short passages locally on CPU…");
        // Even a zero-question new model is actually loaded/validated in isolation.
        auto cmd=L"MANTRA-Brain.exe scan "+std::to_wstring(config.threads)+L" "+std::to_wstring(pending.size());
        int rc=run(box,cmd,true,true,consume);
        for(unsigned i=0;i<pending.size();++i){
            for(auto name:{L"question"+std::to_wstring(i)+L".txt",L"verdict"+std::to_wstring(i)+L".txt",L"verdict"+std::to_wstring(i)+L".txt.tmp"})
                DeleteFileW((box.dir/name).c_str());
        }
        if(!ok||cancel)return false;
        if(rc==-2)continue;
        if(rc||next!=pending.size()){
            message(rc==2?L"Brain model invalid, unsupported or too large. Unreviewed proposals remain unsure.":L"Brain stopped. Cached verdicts kept; unreviewed proposals remain unsure.");
            return false;
        }
        return true;
    }
}
bool work(){
    auto start=Clock::now();
    if(!wait_ready())return false;
    std::wstring failure;OfflineSandbox box(failure,false,true);
    if(!box.create()){message(L"Could not create an offline sandbox.");return false;}
    Cleanup cleanup{box};
    WCHAR exe[MAX_PATH];DWORD n=GetModuleFileNameW(nullptr,exe,MAX_PATH);
    if(!n||n>=MAX_PATH)return false;
    auto folder=fs::path(exe).parent_path();uint64_t bytes=0,mb=0,vb=0;std::string model_sha,vad_sha;
    message(L"Staging and hashing the local models…");
    if(!copy(folder/L"MANTRA-Hearing.exe",box.dir/L"MANTRA-Hearing.exe",128ull<<20,bytes,nullptr)||
       !copy(folder/L"ffmpeg.exe",box.dir/L"ffmpeg.exe",256ull<<20,bytes,nullptr)||
       !copy(config.model,box.dir/L"model.bin",1536ull<<20,mb,&model_sha)||
       !copy(config.vad,box.dir/L"vad.bin",64ull<<20,vb,&vad_sha)){message(L"Could not stage local workers or models. Check file size, disk space and paths.");return false;}
    {
        std::lock_guard<std::mutex> g(lock);status.model_bytes=mb;status.vad_bytes=vb;
        for(size_t i=0;i<64;i++){status.model_hash[i]=model_sha[i];status.vad_hash[i]=vad_sha[i];}
    }
    // Actual model loading occurs only inside the zero-capability AppContainer.
    auto args=L" "+std::to_wstring(config.language)+L" "+std::to_wstring(config.threads);
    message(L"Validating both models in the offline sandbox…");
    int rc;
    do{if(!wait_ready())return false;rc=run(box,L"MANTRA-Hearing.exe validate"+args,true);}while(rc==-2);
    if(rc){message(rc==2?L"Invalid or unsupported speech model (Whisper GGML required).":rc==3?L"Invalid or unsupported VAD model.":rc==4?L"This speech model does not support Danish.":L"Model validation failed in the offline worker.");return false;}
    std::unique_ptr<OfflineSandbox> brain_box;
    std::unique_ptr<Cleanup> brain_cleanup;
    std::string brain_sha;uint64_t bb=0;
    if(config.brain_on){
        brain_box=std::make_unique<OfflineSandbox>(failure,false,true);
        if(!brain_box->create()){message(L"Could not create the offline brain sandbox.");return false;}
        brain_cleanup=std::unique_ptr<Cleanup>(new Cleanup{*brain_box});
        message(L"Staging and hashing the local brain model…");
        if(!copy(folder/L"MANTRA-Brain.exe",brain_box->dir/L"MANTRA-Brain.exe",128ull<<20,bytes,nullptr)||
           !copy(config.brain_model,brain_box->dir/L"brain.gguf",brain::max_model,bb,&brain_sha)){
            message(L"Could not stage the brain model (maximum 3 GB, local GGUF only).");return false;
        }
        std::ifstream in(brain_box->dir/L"brain.gguf",std::ios::binary);
        if(!brain::header(in,bb)){message(L"Invalid GGUF model header.");return false;}
        std::lock_guard<std::mutex> g(lock);status.brain_bytes=bb;
        for(size_t i=0;i<64;i++)status.brain_hash[i]=brain_sha[i];
    }
    std::vector<unsigned> durations;std::string sig=hearing::signature(model_sha,vad_sha,config.language);
    uint64_t total=0,total_bytes=0;
    message(L"Preparing local audio files in book order…");
    for(unsigned i=0;i<config.file_count;i++){
        WCHAR id[80]{};auto name=box.dir/(L"source"+std::to_wstring(i)+L".media");
        if(!copy(config.files[i],name,(16ull<<30)-total_bytes,bytes,nullptr,id)){message(L"Cannot copy the local edition (maximum 16 GB total).");return false;}
        total_bytes+=bytes;
        if(config.local_book&&(i||wcscmp(id,config.identity))){message(L"The local book changed. Reopen the matching edition.");return false;}
        std::ifstream in(name,std::ios::binary);auto index=book_index::parse(in,bytes);
        if(!index.seconds){message(L"Choose unprotected local M4B/M4A files.");return false;}
        durations.push_back(index.duration);total+=index.duration;sig+="/"+utf(id)+":"+std::to_string(index.duration);
    }
    if(total!=config.duration){message(L"Local audio duration does not match this edition. No timings were adjusted.");return false;}
    auto plan=hearing::plan(durations);if(plan.empty())return false;
    hearing::Store db;auto k=key(config.identity,config.duration);
    bool changed=false;
    if(!database(db)||!db.prepare(k,sig,&changed)||!db.prepare_brain(k,brain::signature(brain_sha),config.brain_on!=0)){message(L"Could not open local transcript storage.");return false;}
    {
        std::lock_guard<std::mutex> g(lock);status.total=(unsigned)plan.size();
        if(changed){
            // Deliberate model/language/edition replacement, not an extension.
            // Expire the old snapshot even if loading the new cache fails.
            hearing::Preview empty;empty.total=status.total;
            snapshot(active_preview,config.identity,config.duration,std::move(empty));
            ++restore_generation;
        }
    }
    hearing::Prefix prefix;
    if(!db.prefix(k,plan,prefix)){message(L"Could not read the saved chunks.");return false;}
    auto publish=[&](){
        hearing::Preview result;
        // Finish publishing a committed chunk even if cancel is pressed
        // now; the next decode/transcribe will not begin.
        if(!hearing::preview(prefix,plan,config.duration,result)||!db.brain_annotate(k,result))return false;
        std::lock_guard<std::mutex> g(lock);
        snapshot(active_preview,config.identity,config.duration,std::move(result));
        status.done=prefix.done;status.segments=active_preview.info.segments;status.dropped=active_preview.info.dropped;
        return true;
    };
    if(!publish())return false;
    unsigned target=hearing::episode_end(prefix.done,(unsigned)plan.size(),config.next_chunks);
    unsigned fresh=0;double measured=0;
    for(size_t i=prefix.done;i<target;++i){
        if(!wait_ready())return false;
        auto chunk=plan[i];unsigned dropped=0;std::string body;
        auto tick=Clock::now();
        do{
            if(!wait_ready())return false;
            remove_output(box);message(L"Decoding the next local audio chunk…");
            unsigned pre=chunk.start>=1000?1000:0;
            auto cmd=L"ffmpeg.exe -nostdin -v error -xerror -n -protocol_whitelist file -f mov -ss "+time_arg(chunk.start-pre)+
                L" -i source"+std::to_wstring(chunk.file)+L".media -ss "+time_arg(pre)+L" -t "+time_arg(chunk.end-chunk.start)+
                L" -map 0:a:0 -vn -sn -dn -map_metadata -1 -map_metadata:s:a -1 -map_chapters -1 -ac 1 -ar 16000 -c:a pcm_s16le speech.wav";
            rc=run(box,cmd,false);if(rc==-2)continue;
            if(rc){message(L"Offline audio decoding failed. Finished chunks were kept.");return false;}
            message(L"Listening locally on CPU…");
            rc=run(box,L"MANTRA-Hearing.exe transcribe"+args,true);
        }while(rc==-2);
        if(rc||cancel){message(L"Offline transcription stopped. Finished chunks were kept.");return false;}
        std::string counts;
        if(!read_small(box.dir/L"result.tsv",body,ST_TRANSCRIPT_BYTES)||!read_small(box.dir/L"result.count",counts,16)){message(L"Invalid worker result.");return false;}
        char*end=nullptr;auto d=strtoul(counts.c_str(),&end,10);
        if(counts.empty()||*end||d>UINT32_MAX)return false;dropped=(unsigned)d;
        if(!prefix.append(plan,body,dropped)||!db.save(k,(unsigned)i,body,dropped)){message(L"Could not validate or save the local chunk.");return false;}
        remove_output(box);++fresh;measured+=std::chrono::duration<double>(Clock::now()-tick).count();
        // Keep the published prefix even if the user cancels during the
        // next chunk. The committed data is also reloadable after restart.
        if(!publish())return false;
        {
            std::lock_guard<std::mutex> g(lock);
            status.elapsed=(unsigned)std::chrono::duration_cast<std::chrono::seconds>(Clock::now()-start).count();
            status.eta=fresh?(unsigned)std::min<double>(UINT32_MAX,measured/fresh*(target-i-1)):0;
        }
    }
    if(brain_box&&!brain_phase(*brain_box,db,k,prefix,plan,publish))return false;
    message(prefix.done==plan.size()?L"Local transcript ready; no scenes were saved.":L"Episode ready. Continue when you want more.");
    return true;
}
DWORD WINAPI restore_worker(void*){
    SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN);
    WCHAR id[80];unsigned duration;uint64_t generation;
    {std::lock_guard<std::mutex> g(lock);wcscpy(id,restore_identity);duration=restore_duration;generation=restore_generation;}
    hearing::Preview result;bool ok=false;
    try{
        hearing::Store db;std::vector<hearing::Chunk> plan;hearing::Prefix prefix;
        ok=database(db)&&db.saved(key(id,duration),duration,plan,prefix)&&hearing::preview(prefix,plan,duration,result)&&db.brain_annotate(key(id,duration),result);
    }catch(...){}
    std::lock_guard<std::mutex> g(lock);
    if(generation==restore_generation){
        if(!ok)result={};
        snapshot(saved_preview,id,duration,std::move(result));saved_preview.info.error=!ok;
    }
    restore_running=false;SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_END);return 0;
}

DWORD WINAPI worker(void*){
    SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN);
    bool ok=false;try{ok=work();}catch(...){message(L"Local transcription failed. Finished chunks were kept.");}
    std::lock_guard<std::mutex> g(lock);status.running=0;status.success=ok&&!cancel;status.paused=0;
    if(cancel)wcscpy(status.status,L"Cancelled. Finished chunks were kept.");
    SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_END);return 0;
}
}
extern "C" int hearing_start(const HearingConfig*c){
    if(!c||!c->identity[0]||!c->duration||!c->file_count||c->file_count>HEAR_MAX_FILES||c->existing_count>128||c->language>2||!c->threads||c->threads>128||(c->brain_on&&!c->brain_model[0]))return 0;
    std::lock_guard<std::mutex> g(lock);if(status.running)return 0;
    if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=nullptr;}
    // Do not clear the old prefix during staging. Once prepare/load is
    // complete, publish the entire saved prefix (or zero for a new model).
    if(active_preview.info.revision)saved_preview=std::move(active_preview);
    active_preview={};++restore_generation;config=*c;status={};cancel=false;pause=false;
    job_began=Clock::now();status.running=1;wcscpy(status.status,L"Starting local transcription…");
    thread=CreateThread(nullptr,0,worker,nullptr,0,nullptr);
    if(!thread){status.running=0;return 0;}return 1;
}
extern "C" void hearing_status(HearingStatus*s){std::lock_guard<std::mutex> g(lock);*s=status;if(s->running)s->elapsed=(unsigned)std::chrono::duration_cast<std::chrono::seconds>(Clock::now()-job_began).count();}
extern "C" void hearing_pause(int on){std::lock_guard<std::mutex> g(lock);if(status.running){pause=on!=0;status.paused=on!=0;}}
extern "C" void hearing_cancel(){cancel=true;pause=false;}
extern "C" void hearing_shutdown(){
    hearing_cancel();if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=nullptr;}
    if(restore_thread){WaitForSingleObject(restore_thread,INFINITE);CloseHandle(restore_thread);restore_thread=nullptr;}
    active_preview={};saved_preview={};
}
extern "C" int hearing_request_saved(const WCHAR*id,unsigned duration){
    std::lock_guard<std::mutex> g(lock);
    if(current_preview(id,duration))return 1;
    if(restore_running)return duration==restore_duration&&!wcscmp(id,restore_identity);
    if(restore_thread){WaitForSingleObject(restore_thread,INFINITE);CloseHandle(restore_thread);restore_thread=nullptr;}
    wcscpy(restore_identity,id);restore_duration=duration;++restore_generation;restore_running=true;
    restore_thread=CreateThread(nullptr,0,restore_worker,nullptr,0,nullptr);
    if(!restore_thread){restore_running=false;return 0;}return 1;
}
extern "C" int hearing_preview_status(const WCHAR*id,unsigned duration,HearingPreview*out){
    std::lock_guard<std::mutex> g(lock);
    auto p=current_preview(id,duration);if(!p)return 0;*out=p->info;return 1;
}
extern "C" int hearing_result(const WCHAR*id,unsigned duration,StoryProposal*out,size_t cap,HearingPreview*info){
    std::lock_guard<std::mutex> g(lock);
    auto p=current_preview(id,duration);if(!p||cap<p->proposals.size())return -1;
    std::copy(p->proposals.begin(),p->proposals.end(),out);*info=p->info;return (int)p->proposals.size();
}
extern "C" int hearing_delete(const WCHAR*id,unsigned duration){
    std::lock_guard<std::mutex> g(lock);if(status.running)return 0;
    try{hearing::Store db;if(!database(db)||!db.reset(key(id,duration)))return 0;
        ++restore_generation;
        if(saved_preview.matches(id,duration))saved_preview={};
        if(active_preview.matches(id,duration))active_preview={};
        if(duration==config.duration&&!wcscmp(id,config.identity))status={};
        return 1;
    }catch(...){return 0;}
}

extern "C" int hearing_brain_eval(const WCHAR*model,const WCHAR*fixture){
    try{
        cancel=false;pause=false;
        std::wstring failure;OfflineSandbox box(failure,false,true);
        if(!box.create())return 2;
        Cleanup cleanup{box};
        WCHAR exe[MAX_PATH];DWORD n=GetModuleFileNameW(nullptr,exe,MAX_PATH);
        if(!n||n>=MAX_PATH)return 2;
        uint64_t bytes=0;
        if(!copy(fs::path(exe).parent_path()/L"MANTRA-Brain.exe",box.dir/L"MANTRA-Brain.exe",128ull<<20,bytes,nullptr)||
           !copy(model,box.dir/L"brain.gguf",brain::max_model,bytes,nullptr)||
           !copy(fixture,box.dir/L"brain_cases.txt",1ull<<20,bytes,nullptr))return 2;
        if(run(box,L"MANTRA-Brain.exe --eval 6 0",true,true))return 2;
        std::string answer;if(!read_small(box.dir/L"eval.txt",answer,brain::max_eval_report))return 2;
        // The worker writes only its aggregate score; display it as well as print
        // it because MANTRA is a GUI executable on Windows.
        WCHAR wide[brain::max_eval_report+1]{};if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,answer.c_str(),-1,wide,(int)(brain::max_eval_report+1)))return 2;
        if(AttachConsole(ATTACH_PARENT_PROCESS)){FILE*f=nullptr;freopen_s(&f,"CONOUT$","w",stdout);}
        fprintf(stdout,"%s",answer.c_str());fflush(stdout);
        MessageBoxW(nullptr,wide,L"MANTRA · Brain evaluation",MB_OK|MB_ICONINFORMATION);return 0;
    }catch(...){return 2;}
}
