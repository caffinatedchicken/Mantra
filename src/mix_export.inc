// SPDX-License-Identifier: GPL-3.0-or-later
namespace mix_export {
namespace fs=std::filesystem;
struct Export {
    fs::path dir,encoder,cover;
    wstring name;
    forge::Settings settings;
    std::vector<MixTrack> tracks;
    std::atomic<bool> cancel{false},done{false},retry{false};
    std::atomic<unsigned> current{0};
    std::thread worker,inspector;
    std::atomic<bool> inspected{false};bool estimate_ready=false;
    std::vector<uint64_t> sizes;
    std::mutex guard;
    std::vector<wstring> rows;
    unsigned revision=0;
    wstring error;
    bool started=false;
    void row(unsigned i,const wstring &title,const wchar_t *status){
        std::lock_guard<std::mutex> lock(guard);
        rows[i]=std::to_wstring(i+1)+L". "+title+L" — "+status;++revision;
    }
};
static std::unique_ptr<Export> active;
static HWND window;
static wstring quote(const wstring &arg){
    wstring out=L"\"";size_t slashes=0;
    for(wchar_t c:arg){
        if(c==L'\\'){++slashes;continue;}
        out.append(c==L'"'?2*slashes+1:slashes,L'\\');slashes=0;out+=c;
    }
    out.append(2*slashes,L'\\');return out+L'"';
}
static bool encode(Export &job,const fs::path &input,const fs::path &output,const MixTrack &t,unsigned index){
    std::vector<wstring> args={job.encoder.wstring(),L"-nostdin",L"-v",L"error",L"-xerror",L"-n",
        L"-protocol_whitelist",L"file",L"-f",t.mp3?L"mp3":L"flac",L"-i",input.wstring(),};
    if(!job.cover.empty())args.insert(args.end(),{L"-protocol_whitelist",L"file",L"-f",L"image2",L"-pattern_type",L"none",L"-i",job.cover.wstring()});
    args.insert(args.end(),{L"-map",L"0:a:0",L"-map_metadata",L"0"});
    if(!job.cover.empty())args.insert(args.end(),{L"-map",L"1:v:0",L"-c:v",L"copy",L"-disposition:v",L"attached_pic"});
    else args.insert(args.end(),{L"-map",L"0:v:0?",L"-c:v",L"copy",L"-disposition:v",L"attached_pic"});
    auto audio=forge::audio_args(job.settings);args.insert(args.end(),audio.begin(),audio.end());
    args.insert(args.end(),{L"-metadata",L"album="+job.name,
        L"-metadata",L"album_artist=Various Artists",L"-metadata",L"tracktotal="+std::to_wstring(job.tracks.size()),L"-metadata",L"disc=1/1",
        L"-metadata",L"track="+std::to_wstring(index)+L"/"+std::to_wstring(job.tracks.size()),});
    if(!t.artist.empty())args.insert(args.end(),{L"-metadata",L"artist="+t.artist});
    if(!t.title.empty())args.insert(args.end(),{L"-metadata",L"title="+t.title});
    if(t.mp3 && job.settings.format==forge::Format::FLAC)args.insert(args.end(),{L"-metadata",L"COMMENT=Transcoded from lossy MP3"});
    args.push_back(output.wstring());
    wstring cmd;
    for(const auto &arg:args){if(!cmd.empty())cmd+=L' ';cmd+=quote(arg);}
    STARTUPINFOW start{};start.cb=sizeof(start);PROCESS_INFORMATION pi{};
    if(!CreateProcessW(job.encoder.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW,nullptr,nullptr,&start,&pi))return false;
    CloseHandle(pi.hThread);
    while(WaitForSingleObject(pi.hProcess,150)==WAIT_TIMEOUT){
        if(job.cancel){TerminateProcess(pi.hProcess,1);WaitForSingleObject(pi.hProcess,INFINITE);break;}
    }
    DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);return code==0;
}
static bool download_source(Export &job,const NavRef &ref,const fs::path &file){
    Query q;q.key=ref.key;q.song_id=ref.id;Request request;
    if(!load_login(q) || !open_request(q,request))return false;
    init_cache();uint64_t limit;
    {std::lock_guard<std::mutex> guard(cache_guard);limit=options.mib*MiB;}
    uint64_t total=0;std::ofstream out(file,std::ios::binary);char data[32768];DWORD n=0;
    do{
        if(job.cancel || !WinHttpReadData(request.req.h,data,sizeof(data),&n))return false;
        total+=n;if(total>limit)return false;
        out.write(data,n);
    }while(n && out);
    out.close();
    wchar_t len[32]{};DWORD bytes=sizeof(len);
    if(WinHttpQueryHeaders(request.req.h,WINHTTP_QUERY_CONTENT_LENGTH,nullptr,len,&bytes,nullptr) && total!=wcstoull(len,nullptr,10))return false;
    return total && bool(out);
}
struct Stage{
    fs::path path;
    ~Stage(){std::error_code ec;if(!path.empty())fs::remove_all(path,ec);}
};
static wstring display_title(const MixTrack &t){
    return t.title.empty()?fs::path(t.path).stem().wstring():t.title;
}
static void inspect(Export &job){
    for(size_t i=0;i<job.tracks.size() && !job.cancel;++i){
        auto &t=job.tracks[i];NavRef ref;
        if(nav_ref(t.path,ref)){
            Query q;q.key=ref.key;q.song_id=ref.id;q.describe=true;
            if(load_login(q))fetch(q);
            if(q.ok){if(!q.song_name.empty())t.title=q.song_name;if(!q.artist_name.empty())t.artist=q.artist_name;
                job.sizes[i]=q.song_bytes;t.seconds=q.song_seconds;}
        }else{
            std::error_code ec;auto bytes=fs::file_size(t.path,ec);if(!ec)job.sizes[i]=bytes;
            if(!mp3_path(t.path.c_str())){
                AlbumTags tags{};auto f=drflac_open_file_with_metadata_w(t.path.c_str(),album_tags,&tags,nullptr);
                if(f){t.seconds=(unsigned)((f->totalPCMFrameCount+f->sampleRate-1)/f->sampleRate);
                    t.bits=f->bitsPerSample;t.rate=f->sampleRate;drflac_close(f);
                    if(*tags.title)t.title=wide(tags.title);if(*tags.track_artist)t.artist=wide(tags.track_artist);}
            }
        }
        job.row(i,display_title(t),L"Pending");
    }
}
static void run(Export &job){
    fs::path target=job.dir/job.name;
    if(fs::exists(target)){job.error=L"That compilation folder already exists. Choose a new name.";return;}
    GUID guid{};wchar_t id[40]{};
    if(FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid,id,40))throw std::runtime_error("temp name");
    auto tmp=job.dir/(wstring(L".mantra-")+id);
    if(!fs::create_directory(tmp))throw std::runtime_error("temp folder");
    Stage stage{tmp};
    std::vector<wstring> names(job.tracks.size());
    size_t complete=0;
    while(complete<names.size()){
        for(unsigned i=0;i<job.tracks.size();++i){
            if(job.cancel)return;
            if(!names[i].empty())continue;
            auto t=job.tracks[i];t.mp3=mp3_path(t.path.c_str());
            auto title=display_title(t);job.row(i,title,L"Reading source");
            fs::path input=t.path;NavRef ref;
            if(nav_ref(t.path,ref)){
                input=tmp/L"source.partial";
                if(!download_source(job,ref,input)){
                    job.row(i,title,L"Failed to download (connection or cache limit)");continue;
                }
            }
            if(!t.mp3 && t.title.empty()){
                AlbumTags tags{};auto f=drflac_open_file_with_metadata_w(input.c_str(),album_tags,&tags,nullptr);
                if(f){drflac_close(f);t.title=wide(tags.title);t.artist=wide(tags.track_artist);}
            }
            title=display_title(t);
            bool mp3=job.settings.format==forge::Format::MP3 || (job.settings.format==forge::Format::Original && t.mp3);
            auto filename=forge::filename(i+1,job.tracks.size(),title,mp3);
            job.row(i,title,job.settings.format==forge::Format::Original?L"Copying audio and tagging":L"Encoding");
            bool ok=encode(job,input,tmp/filename,t,i+1);
            if(input==tmp/L"source.partial")fs::remove(input);
            if(job.cancel)return;
            if(!ok){fs::remove(tmp/filename);job.row(i,title,L"Failed to encode or tag");continue;}
            names[i]=filename;job.row(i,title,L"Ready");job.current=++complete;
        }
        if(complete<names.size()){
            job.retry=true;
            while(job.retry && !job.cancel)Sleep(100);
            if(job.cancel)return;
        }
    }
    std::ofstream list(tmp/(job.name+L".m3u8"),std::ios::binary);
    list<<"#EXTM3U\r\n";for(const auto &name:names)list<<utf8(name)<<"\r\n";
    list.close();
    if(job.cancel)return;
    if(!list || !MoveFileW(tmp.c_str(),target.c_str()))throw std::runtime_error("publish");
    stage.path.clear();
}
static wstring field(HWND h,int id){
    HWND c=GetDlgItem(h,id);wstring s(GetWindowTextLengthW(c)+1,L'\0');
    s.resize(GetWindowTextW(c,s.data(),s.size()));return s;
}
static void choices(HWND h,int id,std::initializer_list<const wchar_t*> items,int idx=0){
    for(auto item:items)SendDlgItemMessageW(h,id,CB_ADDSTRING,0,(LPARAM)item);
    SendDlgItemMessageW(h,id,CB_SETCURSEL,idx,0);
}
static int index(HWND h,int id){return (int)SendDlgItemMessageW(h,id,CB_GETCURSEL,0,0);}
static bool pick(HWND h,wchar_t *buf,const wchar_t *filter,const wchar_t *title){
    OPENFILENAMEW d{};d.lStructSize=sizeof(d);d.hwndOwner=h;d.lpstrFilter=filter;d.lpstrFile=buf;
    d.nMaxFile=MAX_PATH;d.Flags=OFN_NOCHANGEDIR|OFN_FILEMUSTEXIST;d.lpstrTitle=title;return GetOpenFileNameW(&d);
}
static forge::Settings settings(HWND h){
    int mode=index(h,2834);forge::Settings s;
    if(!mode)return s;
    s.format=(mode==4 || (mode==5 && index(h,2835)==1))?forge::Format::FLAC:forge::Format::MP3;
    unsigned rates[]={320,256,192,128,96},hz[]={44100,48000,96000};
    s.kbps=mode==2?192:mode==3?128:mode==5?rates[index(h,2836)]:320;
    s.rate=mode==5?hz[index(h,2837)]:44100;s.bits=mode==5 && index(h,2838)==1?24:16;
    return s;
}
static void estimate(HWND h,Export &job){
    auto s=settings(h);int mode=index(h,2834);
    for(int id:{2835,2836,2837,2838})EnableWindow(GetDlgItem(h,id),mode==5);
    if(mode==5){
        EnableWindow(GetDlgItem(h,2836),s.format==forge::Format::MP3);
        EnableWindow(GetDlgItem(h,2838),s.format==forge::Format::FLAC);
    }
    double bytes=0;unsigned unknown=0;
    for(size_t i=0;i<job.tracks.size();++i){
        const auto &t=job.tracks[i];
        if(s.format==forge::Format::Original && job.sizes[i]){bytes+=job.sizes[i];continue;}
        if(t.seconds){
            if(s.format==forge::Format::MP3)bytes+=t.seconds*(s.kbps*125.);
            else if(s.format==forge::Format::FLAC)bytes+=double(t.seconds)*s.rate*s.bits/8*2*0.65;
            else if(t.kbps)bytes+=t.seconds*(t.kbps*125.);
            else if(t.rate && t.bits)bytes+=double(t.seconds)*t.rate*t.bits/8*2*0.65;
            else ++unknown;
        }else ++unknown;
    }
    wstring text=L"Estimated size: ";
    if(bytes)text+=std::to_wstring((unsigned long long)(bytes/1048576+0.99))+L" MiB";
    if(unknown)text+=(bytes?L" plus ":L"")+std::to_wstring(unknown)+L" tracks of unknown size";
    SetDlgItemTextW(h,2840,text.c_str());
}
static bool valid_name(const wstring &name){
    if(name.empty() || name.size()>110 || name.find_first_of(L"<>:\"/\\|?*")!=name.npos || name.back()==L'.' || name.back()==L' ')return false;
    for(auto c:name)if(c<32)return false;
    auto stem=name.substr(0,name.find(L'.'));
    return !(PathIsFileSpecW(name.c_str())==FALSE || !_wcsicmp(stem.c_str(),L"CON") || !_wcsicmp(stem.c_str(),L"NUL") ||
        !_wcsicmp(stem.c_str(),L"PRN") || !_wcsicmp(stem.c_str(),L"AUX") ||
        (stem.size()==4 && (!_wcsnicmp(stem.c_str(),L"COM",3)||!_wcsnicmp(stem.c_str(),L"LPT",3)) && iswdigit(stem[3])));
}
static INT_PTR CALLBACK progress(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(!active)return FALSE;
    auto &job=*active;int cmd=LOWORD(w);
    if(msg==WM_INITDIALOG){
        theme_dialog(h);wchar_t desktop[MAX_PATH]{};
        SHGetFolderPathW(nullptr,CSIDL_DESKTOPDIRECTORY,nullptr,0,desktop);
        SetDlgItemTextW(h,2831,L"Party Mix Vol. 1");SetDlgItemTextW(h,2832,desktop);
        choices(h,2834,{L"Original quality (copy audio)",L"MP3 320 kbps",L"MP3 192 kbps",L"MP3 128 kbps",L"FLAC 16-bit / 44.1 kHz",L"Custom"});
        choices(h,2835,{L"MP3",L"FLAC"});choices(h,2836,{L"320 kbps",L"256 kbps",L"192 kbps",L"128 kbps",L"96 kbps"});
        choices(h,2837,{L"44.1 kHz",L"48 kHz",L"96 kHz"});choices(h,2838,{L"16-bit",L"24-bit"});
        job.sizes.resize(job.tracks.size());job.rows.resize(job.tracks.size());
        for(unsigned i=0;i<job.tracks.size();i++){job.row(i,display_title(job.tracks[i]),L"Pending");SendDlgItemMessageW(h,2841,LB_ADDSTRING,0,(LPARAM)job.rows[i].c_str());}
        EnableWindow(GetDlgItem(h,2843),FALSE);EnableWindow(GetDlgItem(h,2842),FALSE);
        SetDlgItemTextW(h,2840,L"Reading track information…");
        try{job.inspector=std::thread([&job]{try{inspect(job);}catch(...){}job.inspected=true;});}
        catch(...){job.inspected=true;}
        SetTimer(h,1,200,nullptr);return TRUE;
    }
    if(msg==WM_COMMAND && HIWORD(w)==CBN_SELCHANGE && cmd>=2834 && cmd<=2838){if(job.estimate_ready)estimate(h,job);return TRUE;}
    if(msg==WM_COMMAND && cmd==2833){
        BROWSEINFOW bi{};bi.hwndOwner=h;bi.lpszTitle=L"Choose the parent folder or drive";bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
        auto item=SHBrowseForFolderW(&bi);if(item){wchar_t path[MAX_PATH]{};if(SHGetPathFromIDListW(item,path))SetDlgItemTextW(h,2832,path);CoTaskMemFree(item);}return TRUE;
    }
    if(msg==WM_COMMAND && cmd==2839){
        wchar_t cover[MAX_PATH]{};if(pick(h,cover,L"Cover art (*.png, *.jpg)\0*.png;*.jpg;*.jpeg\0",L"Choose compilation cover")){
            SetDlgItemTextW(h,2844,cover);}return TRUE;
    }
    if(msg==WM_COMMAND && cmd==2843){job.retry=false;EnableWindow(GetDlgItem(h,2843),FALSE);return TRUE;}
    if(msg==WM_COMMAND && cmd==2842 && job.estimate_ready && !job.started){
        job.cover=field(h,2844);job.name=field(h,2831);job.dir=field(h,2832);job.settings=settings(h);
        std::error_code ec;
        if(!job.cover.empty() && (!job.cover.is_absolute() || !fs::is_regular_file(job.cover,ec))){SetDlgItemTextW(h,2840,L"Choose a readable PNG or JPEG cover.");return TRUE;}
        if(!valid_name(job.name)|| !job.dir.is_absolute() || !fs::is_directory(job.dir,ec)){
            SetDlgItemTextW(h,2840,L"Enter a valid compilation name and destination folder.");return TRUE;}
        if(fs::exists(job.dir/job.name,ec)){SetDlgItemTextW(h,2840,L"That folder already exists. Choose a new compilation name.");return TRUE;}
        if(job.settings.format==forge::Format::MP3 && job.settings.rate>48000){SetDlgItemTextW(h,2840,L"MP3 supports 44.1 or 48 kHz here.");return TRUE;}
        wchar_t exe[MAX_PATH]{};GetModuleFileNameW(nullptr,exe,MAX_PATH);job.encoder=fs::path(exe).parent_path()/L"ffmpeg.exe";
        if(!fs::is_regular_file(job.encoder,ec)){
            wchar_t encoder[MAX_PATH]=L"ffmpeg.exe";
            if(!pick(h,encoder,L"FFmpeg (ffmpeg.exe)\0ffmpeg.exe\0",L"Choose FFmpeg for tagging and conversion"))return TRUE;
            job.encoder=encoder;
        }
        try{job.worker=std::thread([&job]{try{run(job);}catch(...){job.error=L"Could not finish the compilation. Check disk space and destination.";}job.done=true;});}
        catch(...){SetDlgItemTextW(h,2840,L"Could not start export.");return TRUE;}
        job.started=true;EnableWindow(GetDlgItem(h,2844),FALSE);for(int id=2831;id<=2839;id++)EnableWindow(GetDlgItem(h,id),FALSE);
        EnableWindow(GetDlgItem(h,2842),FALSE);SetTimer(h,1,200,nullptr);return TRUE;
    }
    if(msg==WM_TIMER){
        {std::lock_guard<std::mutex> lock(job.guard);
         if(job.revision){
            auto top=SendDlgItemMessageW(h,2841,LB_GETTOPINDEX,0,0);SendDlgItemMessageW(h,2841,LB_RESETCONTENT,0,0);
            for(auto &row:job.rows)SendDlgItemMessageW(h,2841,LB_ADDSTRING,0,(LPARAM)row.c_str());
            SendDlgItemMessageW(h,2841,LB_SETTOPINDEX,top,0);job.revision=0;}}
        if(!job.started){
            if(job.inspected && !job.estimate_ready){
                if(job.inspector.joinable())job.inspector.join();job.estimate_ready=true;estimate(h,job);EnableWindow(GetDlgItem(h,2842),TRUE);
            }
            return TRUE;
        }
        EnableWindow(GetDlgItem(h,2843),job.retry && !job.cancel);
        wstring status=job.cancel?L"Cancelling…":std::to_wstring(job.current.load())+L" / "+std::to_wstring(job.tracks.size())+L" ready";
        if(job.retry)status+=L" · Retry failed tracks or cancel";
        if(job.done){KillTimer(h,1);job.worker.join();status=job.cancel?L"Cancelled.":!job.error.empty()?job.error:L"Saved to "+(job.dir/job.name).wstring();SetDlgItemTextW(h,2,L"Close");}
        SetDlgItemTextW(h,2840,status.c_str());return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && cmd==IDCANCEL)){
        if(job.started && !job.done){job.cancel=true;return TRUE;}
        DestroyWindow(h);return TRUE;
    }
    if(msg==WM_DESTROY){
        job.cancel=true;if(job.inspector.joinable())job.inspector.join();if(job.worker.joinable())job.worker.join();window=nullptr;active.reset();return TRUE;
    }
    return FALSE;
}
static void open(std::vector<MixTrack> tracks){
    if(window){ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);return;}
    active=std::make_unique<Export>();active->tracks=std::move(tracks);
    window=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(2820),nullptr,progress,0);
    if(window)ShowWindow(window,SW_SHOW);else active.reset();
}
}
extern "C" bool write_mix_m3u(const wchar_t*,int,const wchar_t* const*);
static void save_mix_dialog(HWND h,std::vector<MixTrack> tracks,bool portable){
    namespace fs=std::filesystem;
    if(portable){mix_export::open(std::move(tracks));return;}
    wchar_t file[MAX_PATH]=L"Party Mix";OPENFILENAMEW dialog{};dialog.lStructSize=sizeof(dialog);dialog.hwndOwner=h;
    dialog.lpstrTitle=portable?L"Name your MP3 mix folder":L"Save mix playlist";
    dialog.lpstrFilter=L"UTF-8 playlist (*.m3u8)\0*.m3u8\0";
    dialog.lpstrFile=file;dialog.nMaxFile=MAX_PATH;dialog.lpstrDefExt=L"m3u8";dialog.nFilterIndex=1;
    dialog.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT;
    if(!GetSaveFileNameW(&dialog))return;
    if(!portable){
        std::vector<const wchar_t*> paths;for(auto &track:tracks)paths.push_back(track.path.c_str());
        SetDlgItemTextW(h,2805,write_mix_m3u(file,(int)paths.size(),paths.data())?L"Playlist saved.":L"Could not save the playlist.");return;
    }
}
