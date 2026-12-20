// SPDX-License-Identifier: GPL-3.0-or-later
namespace shelf {
struct Guard {
    SRWLOCK *lock;
    explicit Guard(SRWLOCK &v):lock(&v){AcquireSRWLockExclusive(lock);}
    ~Guard(){ReleaseSRWLockExclusive(lock);}
    Guard(const Guard&)=delete;
};
struct Worker {
    BookPlayer &p;
    Link link;
    Api api;
    // Serialize the session and its token. Never wait for I/O under the audio lock.
    SRWLOCK wire=SRWLOCK_INIT;
    HANDLE thread=nullptr,exclusive=nullptr;
    bool linked=false,first=true,conflicted=false;
    string session;
    Progress offered;
    Marks offeredMarks;
    uint64_t heard=0;
    unsigned nav=0;
    explicit Worker(BookPlayer &player):p(player){api.stop=p.stop;}
    ~Worker(){
        if(thread){SetEvent(p.stop);WaitForSingleObject(thread,INFINITE);CloseHandle(thread);}
        if(exclusive)CloseHandle(exclusive);
    }
    void attach(const WCHAR *identity,unsigned duration){
        if(!load(identity,link))return;
        if(p.stream[0]?link.ed.extension!="hls":!link.ed.fits(duration,link.ed.size))return;
        wstring key=L"Local\\MANTRA.Storyteller."+wstring(identity);
        Guard guard(p.lock);
        exclusive=CreateMutexW(nullptr,FALSE,key.c_str());
        if(!exclusive || GetLastError()==ERROR_ALREADY_EXISTS){p.shelf=SHELF_BUSY;return;}
        linked=true;p.shelf=SHELF_CHECK;p.hold=TRUE;
        if(!p.stream[0])link.path=p.path;
    }
    void start(){
        if(linked && !(thread=CreateThread(nullptr,0,run,this,0,nullptr)))report(SHELF_STORAGE);
    }
    void closeSession(){
        if(!session.empty() && api.authenticated)api.send(L"POST","/api/session/"+session+"/close",{});
        session.clear();
    }
    void jump(unsigned ms){
        p.target=p.position=std::min(ms,p.duration>100?p.duration-100:0u);
        p.revision++;free(p.next.pcm);p.next={};p.state=BOOK_WAITING;SetEvent(p.wake);
    }
    void report(int status){
        Guard guard(p.lock);
        SetEvent(p.wake);
        if(!p.decision || status==SHELF_CONFLICT || status==SHELF_DONE){
            p.shelf=status;p.hold=FALSE;
        }
        if(status==SHELF_CONFLICT || status==SHELF_DONE){
            p.paused=TRUE;p.remoteMs=offered.ms;p.localMs=link.journal.local.ms;
        }
    }
    bool connect(){
        if(EggVault(EGG_STATE,nullptr)!=EGG_OPEN){api.invalidate();return false;}
        if(!api.authenticated){
            MusicAccount a;
            api.user=link.user;
            if(!account(a,link.accountId) || !api.setup(a) || !api.login())return false;
        }
        return api.allowed();
    }
    const WCHAR *prepareStream(std::vector<book_index::Chapter> &chapters){
        attach(p.stream,0);
        if(!linked)return L"Stream unavailable. Reopen this book from Audiobookshelf.";
        if(!connect())return api.error;
        Json item;
        Edition current;
        if(!api.describe(link.ed.item,current,true,&item))return api.error;
        if(!link.ed.same(current))return L"Server edition changed. Reopen Audiobookshelf.";
        chapters=streamChapters(item,current.duration);
        return nullptr;
    }
    bool active(unsigned revision){
        Guard state(p.lock);
        return p.revision==revision && !p.paused && !p.hold && WaitForSingleObject(p.stop,0)==WAIT_TIMEOUT;
    }
    const WCHAR *fetchAudio(unsigned first,unsigned beyond,unsigned revision,string (&parts)[2]){
        // Fetch a complete decoder input from one session. Never concatenate
        // packets across a restart, or move the listening position to skip a gap.
        SegmentRetry retry;
        ULONGLONG started=GetTickCount64();
        string source;
        unsigned i=first;
        while(i<beyond){
            {
                Guard access(wire);
                if(!active(revision))return L"Stream interrupted.";
                if(session.empty() || !api.authenticated)return L"Audiobookshelf stream unavailable. Check Egg Vault and server transcoding.";
                if(source!=session){source=session;i=first;}
                if(api.media("/hls/"+session+"/"+segmentName(i),parts[i-first],8*1024*1024)){
                    ++i;
                    Guard state(p.lock);p.waitingSegment=0;
                    continue;
                }
                if(api.status!=404)return L"Stream interrupted. Check Egg Vault, ChickenShield and the server, then press Play.";
                {Guard state(p.lock);p.waitingSegment=i+1;}
                auto action=retry.missing(GetTickCount64()-started);
                if(action==SegmentRetry::Probe && !api.checkPlaylist(session,link.ed.duration)){
                    if(api.status!=404)return L"Cannot verify the Audiobookshelf playlist. Check the server and press Play.";
                    action=SegmentRetry::Reopen;
                }
                if(action==SegmentRetry::Reopen && active(revision)){
                    Edition current;
                    if(!api.describe(link.ed.item,current,true) || !link.ed.same(current))
                        return L"Cannot verify the server edition. Reopen Audiobookshelf.";
                    if(!active(revision))return L"Stream interrupted.";
                    closeSession();
                    if(!active(revision) || !api.authenticated || !api.start(link.ed,session))
                        return L"Cannot reopen the Audiobookshelf stream. Check server transcoding and press Play.";
                    retry.reopened=true;source.clear();
                    continue;
                }
            }
            // Leave wire free for sync. A seek or pause cancels this wait too.
            unsigned delay=retry.delay(GetTickCount64()-started);
            if(!delay){
                swprintf(p.streamError,144,L"Audiobookshelf audio segment %u still missing (HTTP 404). Check server transcoding and press Play.",i);
                return p.streamError;
            }
            while(delay){
                unsigned step=std::min(delay,100u);
                if(WaitForSingleObject(p.stop,step)!=WAIT_TIMEOUT || !active(revision))return L"Stream interrupted.";
                delay-=step;
            }
        }
        return nullptr;
    }
    bool localMarks(Marks &m){
        BookMark marks[BOOK_MARKS];
        int n=book_load_marks(p.identity,marks,p.duration);
        if(n<0)return false;
        for(int i=0;i<n;i++){
            string title=utf8(marks[i].name);
            if(title.empty() || !m.emplace(marks[i].ms/1000,title).second)return false;
        }
        return true;
    }
    bool saveMarks(const Marks &before,const Marks &merged){
        if(before==merged)return true;
        Guard change(p.markLock);
        Marks now;
        if(!localMarks(now) || before!=now)return false;
        BookMark marks[BOOK_MARKS]={};int n=0;
        for(auto &m:merged){
            auto title=wide(m.second);
            if(title.empty() || title.size()>=BOOK_NAME || m.first*1000>=p.duration)return false;
            marks[n].ms=m.first*1000;wcscpy(marks[n++].name,title.c_str());
        }
        if(!book_save_marks(p.identity,marks,n))return false;
        Guard update(p.lock);p.refreshMarks=TRUE;return true;
    }
    int syncMarks(int choice){
        Marks pc,remote,merged;
        if(!localMarks(pc))return SHELF_MARKS;
        if(!api.readMarks(link.ed,remote))return SHELF_OFFLINE;
        for(auto &m:remote)if(wide(m.second).empty() || wide(m.second).size()>=BOOK_NAME)return SHELF_MARKS;
        int prefer=(choice==SYNC_PC || choice==SYNC_PHONE) && offeredMarks==remote?choice:0;
        if(!merge(link.baseline,pc,remote,merged,prefer)){
            offeredMarks=remote;return SHELF_CONFLICT;
        }
        if(remote!=merged){
            Marks latest;
            if(!api.readMarks(link.ed,latest) || latest!=remote)return SHELF_OFFLINE;
            for(const auto &m:merged)if(label(remote,m.first)!=m.second &&
                !api.changeMark(link.ed,m.first,m.second,remote.count(m.first)!=0))return SHELF_OFFLINE;
            for(const auto &m:remote)if(!merged.count(m.first) &&
                !api.changeMark(link.ed,m.first,{},false))return SHELF_OFFLINE;
            Marks saved;
            if(!api.readMarks(link.ed,saved) || saved!=merged)return SHELF_OFFLINE;
        }
        if(!saveMarks(pc,merged))return SHELF_MARKS;
        link.baseline=merged;
        return persist(link)?SHELF_ONLINE:SHELF_STORAGE;
    }
    int conflict(const Progress &remote){
        offered=remote;conflicted=true;
        return SHELF_CONFLICT;
    }
    int transmit(Progress remote){
        auto &j=link.journal;
        if(session.empty() && !api.start(link.ed,session))return SHELF_OFFLINE;
        Progress check;
        if(!api.read(link.ed,check))return SHELF_OFFLINE;
        if(!(check==remote))return conflict(check);
        // Keep a durable intent until the server confirms the exact source position.
        // The session endpoint adds a delta. Never resend listening time after
        // a lost reply. Restore the delta only on a definite rejection.
        Journal attempt=j;
        j.sending=true;j.frames=0;
        if(!persist(link)){j=attempt;return SHELF_STORAGE;}
        if(!api.sync(session,link.ed,attempt)){
            if(api.status==401 || api.status==403 || api.status==404 || api.status==429){
                if(api.status==404)session.clear();
                j=attempt;
                if(!persist(link))return SHELF_STORAGE;
            }
            return SHELF_OFFLINE;
        }
        if(!api.read(link.ed,check))return SHELF_OFFLINE;
        if(std::abs((int)check.ms-(int)j.local.ms)>2)return conflict(check);
        if(check.finished!=j.local.finished && (j.local.finished || remote.finished)){
            if(!api.finish(link.ed,j.local) || !api.read(link.ed,check))return SHELF_OFFLINE;
            if(!check.matches(j.local))return conflict(check);
        }
        j.accept(check);
        if(!persist(link))return SHELF_STORAGE;
        return SHELF_ONLINE;
    }
    int reconcile(int choice,bool closing){
        auto &j=link.journal;
        if(conflicted && choice!=SYNC_PC && choice!=SYNC_PHONE)return SHELF_CONFLICT;
        if(choice==SYNC_RETRY)api.denied=false;
        if(api.denied)return SHELF_OFFLINE;
        if(!connect())return EggVault(EGG_STATE,nullptr)==EGG_OPEN?SHELF_OFFLINE:SHELF_LOCKED;
        Edition current;
        if(!api.describe(link.ed.item,current,p.stream[0]!=0))return api.status==200?SHELF_CHANGED:SHELF_OFFLINE;
        if(!link.ed.same(current))return SHELF_CHANGED;
        Progress remote;
        if(!api.read(link.ed,remote))return SHELF_OFFLINE;
        bool resolving=conflicted && (choice==SYNC_PC || choice==SYNC_PHONE);
        if(conflicted && (!resolving || !(offered==remote)))return conflict(remote);
        auto plan=j.plan(remote);
        if(link.initial && j.dirty && j.local.matches(remote))plan=Plan::Accepted;
        if(resolving)plan=choice==SYNC_PC?Plan::Push:Plan::Pull;
        if(plan==Plan::Conflict || (j.sending && plan==Plan::Push && !resolving))return conflict(remote);
        if(plan==Plan::Pull || plan==Plan::Accepted || (first && plan==Plan::Same)){
            Guard guard(p.lock);
            if(p.listened!=heard || p.navigation!=nav)return conflict(remote);
            if(!closing && p.state<BOOK_FINISHED){
                unsigned at=remote.finished?0:remote.ms;
                if(first && at)at-=std::min(at,1000*p.rewind_seconds);
                if(p.position!=at)jump(at);
            }
            j.accept(remote);
        }
        if(resolving && choice==SYNC_PC){
            j.base=remote;j.dirty=true;j.sending=false;
        }
        conflicted=false;
        link.initial=false;
        if(!persist(link))return SHELF_STORAGE;
        if(plan==Plan::Push){
            int result=transmit(remote);
            if(result!=SHELF_ONLINE)return result;
        }
        int marks=syncMarks(choice);
        if(marks==SHELF_CONFLICT)return conflict(j.base);
        if(marks!=SHELF_ONLINE && marks!=SHELF_MARKS)return marks;
        if(j.base.finished && !closing && (first || plan==Plan::Pull || p.shelf==SHELF_DONE) && choice!=SYNC_RESTART){
            offered=j.base;return SHELF_DONE;
        }
        if(!closing && session.empty() && !api.start(link.ed,session))return SHELF_OFFLINE;
        return marks;
    }
    void loop(){
        HANDLE waits[]={p.stop,p.shelfEvent};
        ULONGLONG next=0;
        for(;;){
            DWORD wake=first?WAIT_OBJECT_0+1:WaitForMultipleObjects(2,waits,FALSE,5000);
            bool closing=WaitForSingleObject(p.stop,0)==WAIT_OBJECT_0;
            auto &j=link.journal;
            int choice;bool changed;
            {
                Guard guard(p.lock);
                choice=p.decision;p.decision=0;
                changed=p.listened!=heard || p.navigation!=nav || p.state==BOOK_FINISHED || choice==SYNC_RESTART;
                if(changed){
                    j.frames+=p.listened-heard;heard=p.listened;nav=p.navigation;
                    j.local.ms=std::min(p.position,link.ed.duration);
                    j.local.finished=p.state==BOOK_FINISHED;
                    j.dirty=true;
                }
            }
            bool due=closing || wake!=WAIT_TIMEOUT || GetTickCount64()>=next;
            if((changed || first) && !persist(link))report(SHELF_STORAGE);
            else if(due){
                Guard access(wire);
                int result=reconcile(choice,closing);
                if(result==SHELF_CONFLICT || result==SHELF_CHANGED)closeSession();
                if(result==SHELF_OFFLINE || result==SHELF_LOCKED)api.invalidate();
                report(result);
                next=GetTickCount64()+15000;
            }
            first=false;
            if(closing){Guard access(wire);closeSession();return;}
        }
    }
    static DWORD WINAPI run(void *ctx){
        auto &w=*static_cast<Worker*>(ctx);
        try{w.loop();}catch(...){w.report(SHELF_STORAGE);}
        return 0;
    }
};
}
