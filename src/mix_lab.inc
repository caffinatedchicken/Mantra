// SPDX-License-Identifier: GPL-3.0-or-later
extern "C" int mix_enqueue(const wchar_t **paths,int count);
struct MixRun{
    std::shared_ptr<Snapshot> catalog;
    wstring artist,status;
    unsigned limit=10;
    bool last=false,singles=false;
    std::atomic<bool> stop{false},done{false};
    std::vector<MixTrack> tracks;
    std::vector<wstring> ranking;
};
static void generate_mix(MixRun &mix){
    auto artist=normal(mix.artist);
    if(mix.ranking.empty()){
        auto key=mix.last?saved_key():wstring{};
        if(mix.last && !valid_key(key)){mix.status=L"Save your Last.fm key in Rabbit Hole first.";return;}
        Result top;
        if(mix.last)lookup(mix.artist,key,top,true);else brainz_lookup(mix.artist,top,true);
        SecureZeroMemory(key.data(),key.size()*sizeof(wchar_t));
        if(top.names.empty()){mix.status=top.message.empty()?L"No ranking available.":top.message;return;}
        mix.singles=top.singles;mix.ranking=std::move(top.names);
    }
    std::map<wstring,MixTrack> matches;
    for(auto &name:mix.ranking)matches.emplace(mix_key(name),MixTrack{});
    int unavailable=0;
    auto &r=mix.catalog->r;
    for(int i:mix.catalog->albums.at(artist)){
        if(mix.stop)return;
        wstring album=wide(roulette_title(r,i));auto split=album.find(L" — ");
        if(split!=wstring::npos)album.erase(0,split+3);
        if(*roulette_server(r,i)){
            Query q;q.mix_metadata=true;q.key=roulette_server(r,i);q.album_id=roulette_album_id(r,i);
            if(load_login(q))fetch(q);
            if(!q.ok){++unavailable;continue;}
            for(size_t j=0;j<q.songs.size();j++){
                if(normal(q.mix_artists[j])!=artist)continue;
                auto &m=q.qualities[j];
                mix_consider(matches,{q.songs[j],q.mix_titles[j],album,wcsncmp(roulette_path(r,i),L"Ampache · ",10)==0?L"Ampache":L"Navidrome",m.bits,m.rate,m.kbps,q.durations[j],mp3_path(q.songs[j].c_str())!=0});
            }
        }else{
            namespace fs=std::filesystem;std::error_code ec;
            for(fs::directory_iterator it(roulette_path(r,i),ec),end;!ec && it!=end;it.increment(ec)){
                if(mix.stop)return;
                auto path=it->path();if(normal(path.extension().wstring())!=L".flac")continue;
                AlbumTags tags{};auto f=drflac_open_file_with_metadata_w(path.c_str(),album_tags,&tags,nullptr);
                if(!f)continue;
                unsigned bits=f->bitsPerSample,rate=f->sampleRate,seconds=rate?(unsigned)(f->totalPCMFrameCount/rate):0;
                drflac_close(f);
                if(normal(wide(*tags.track_artist?tags.track_artist:tags.artist))!=artist)continue;
                mix_consider(matches,{path.wstring(),wide(tags.title),album,L"Local",bits,rate,0,seconds,false});
            }
            if(ec)++unavailable;
        }
    }
    for(auto &name:mix.ranking){
        auto it=matches.find(mix_key(name));
        if(it!=matches.end() && !it->second.path.empty()){
            mix.tracks.push_back(std::move(it->second));matches.erase(it);
            if(mix.tracks.size()==mix.limit)break;
        }
    }
    mix.status=(mix.singles?L"MusicBrainz singles (popularity unavailable). ":L"")+std::to_wstring(mix.tracks.size())+L" of "+std::to_wstring(mix.limit)+L" matched. Ctrl-click to change the selection.";
    if(unavailable)mix.status+=L" Unavailable albums: "+std::to_wstring(unavailable);
}
struct MixWindow{
    wstring artist;std::shared_ptr<MixRun> run;
    std::vector<wstring> ranks;bool singles=false;
};
static INT_PTR CALLBACK mix_proc(HWND h,UINT msg,WPARAM w,LPARAM l){
    auto state=(MixWindow*)GetWindowLongPtrW(h,DWLP_USER);
    if(msg==WM_INITDIALOG){
        state=(MixWindow*)l;SetWindowLongPtrW(h,DWLP_USER,l);theme_dialog(h);
        SetDlgItemTextW(h,2801,(state->artist+L" · Greatest Hits").c_str());
        for(auto t:{L"Top 5",L"Top 10",L"Top 20",L"Top 50"})SendDlgItemMessageW(h,2802,CB_ADDSTRING,0,(LPARAM)t);
        SendDlgItemMessageW(h,2802,CB_SETCURSEL,1,0);EnableWindow(GetDlgItem(h,2806),FALSE);
        return TRUE;
    }
    if(!state)return FALSE;
    if(msg==WM_TIMER && state->run && state->run->done){
        KillTimer(h,1);auto &mix=*state->run;
        state->singles=mix.singles;state->ranks=mix.ranking;
        for(auto &t:mix.tracks){
            auto label=t.title+L"   ·   "+t.album+L"   ·   "+t.source+L"   ·   "+rabbit_quality(t.bits,t.rate,t.mp3,t.kbps);
            if(t.seconds){wchar_t duration[32];swprintf(duration,32,L"   %u:%02u",t.seconds/60,t.seconds%60);label+=duration;}
            SendDlgItemMessageW(h,2804,LB_ADDSTRING,0,(LPARAM)label.c_str());
        }
        SendDlgItemMessageW(h,2804,LB_SETSEL,TRUE,-1);
        SetDlgItemTextW(h,2805,mix.status.c_str());EnableWindow(GetDlgItem(h,2803),TRUE);
        EnableWindow(GetDlgItem(h,2806),!mix.tracks.empty());return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(w)==2803){
        if(state->run && !state->run->done)return TRUE;
        static const unsigned limits[]={5,10,20,50};
        auto idx=SendDlgItemMessageW(h,2802,CB_GETCURSEL,0,0);if(idx<0 || idx>3)return TRUE;
        auto mix=std::make_shared<MixRun>();mix->last=use_lastfm;mix->artist=state->artist;mix->catalog=library;
        mix->singles=state->singles;mix->limit=limits[idx];mix->ranking=state->ranks;state->run=mix;
        SendDlgItemMessageW(h,2804,LB_RESETCONTENT,0,0);
        EnableWindow(GetDlgItem(h,2803),FALSE);EnableWindow(GetDlgItem(h,2806),FALSE);
        SetDlgItemTextW(h,2805,L"Matching ranked titles against your albums…");
        try{std::thread([mix]{
            HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            try{generate_mix(*mix);}catch(...){mix->status=L"Could not complete the mix.";mix->tracks.clear();}
            if(SUCCEEDED(hr))CoUninitialize();mix->done=true;
        }).detach();}catch(...){mix->status=L"Could not start the mix.";mix->done=true;}
        SetTimer(h,1,180,nullptr);return TRUE;
    }
    if(msg==WM_COMMAND && LOWORD(w)==2806 && state->run && state->run->done){
        std::vector<const wchar_t*> paths;
        for(size_t i=0;i<state->run->tracks.size();i++)if(SendDlgItemMessageW(h,2804,LB_GETSEL,i,0)>0)paths.push_back(state->run->tracks[i].path.c_str());
        if(paths.empty()){SetDlgItemTextW(h,2805,L"Select at least one track.");return TRUE;}
        if(mix_enqueue(paths.data(),(int)paths.size()))EndDialog(h,IDOK);
        else SetDlgItemTextW(h,2805,L"Could not add the mix.");return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)){
        if(state->run)state->run->stop=true;KillTimer(h,1);EndDialog(h,IDCANCEL);return TRUE;
    }
    return FALSE;
}
static void open_mix(HWND owner){
    auto artist=selected_artist();
    if(!library || library->done!=1 || !library->albums.count(normal(artist))){
        SetDlgItemTextW(owner,Status,L"Select an artist with indexed albums in your library.");return;
    }
    MixWindow state{artist};DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(2800),owner,mix_proc,(LPARAM)&state);
}
