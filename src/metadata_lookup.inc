// SPDX-License-Identifier: GPL-3.0-or-later
namespace forge_lookup {
static void draw_art(DRAWITEMSTRUCT &d,HBITMAP art,const wchar_t *empty){
    auto dc=d.hDC;RECT r=d.rcItem;
    SetDCBrushColor(dc,theme_surface());FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    if(!art){
        SetTextColor(dc,theme_ink());SetBkMode(dc,TRANSPARENT);
        RECT bounds=r;
        constexpr UINT format=DT_CENTER|DT_WORDBREAK|DT_NOPREFIX;
        int height=DrawTextW(dc,empty,-1,&bounds,format|DT_CALCRECT);
        if(height>0 && height<r.bottom-r.top)r.top+=(r.bottom-r.top-height)/2;
        DrawTextW(dc,empty,-1,&r,format);
        return;
    }
    int w=r.right-r.left,h=r.bottom-r.top,n=std::min(w,h);
    HDC mem=CreateCompatibleDC(dc);
    if(!mem)return;
    auto old=SelectObject(mem,art);
    SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,nullptr);
    StretchBlt(dc,(w-n)/2,(h-n)/2,n,n,mem,0,0,256,256,SRCCOPY);
    SelectObject(mem,old);DeleteDC(mem);
}

enum {Fetch=5430,Window,Credit,Title,SearchMB,SearchWiki,List,Preview,Picture,SaveText,GetCover,SaveImage,Notice,AutoArt,Services};
#include "metadata_fetch.inc"
struct Session {
    const std::shared_ptr<metadata_archive::Entry> &current;
    std::shared_ptr<metadata_archive::Entry> entry;
    wstring artist,title;
    wstring hint;
    Results rows;
    int selected=-1;
    std::shared_ptr<Job> work,image;
    bool changed=false;
    const Result *match()const{return selected>=0 && (size_t)selected<rows.size()?&rows[selected]:nullptr;}
    bool can_fetch()const{
        auto row=match();
        return row && (entry->artist?(!row->artist_id.empty() || photo_name(row->photo)):!row->release.empty());
    }
};
static void hint(HWND h,Session &s,const wstring &message){
    s.hint=message;
    InvalidateRect(GetDlgItem(h,Picture),nullptr,TRUE);
}
static void notice(HWND h,const wstring &s){SetDlgItemTextW(h,Notice,s.c_str());}
static void controls(HWND h,const Session &s){
    bool idle=!s.work;
    auto row=s.match();
    for(int id:{Credit,Title,SearchMB,SearchWiki,List,AutoArt})EnableWindow(GetDlgItem(h,id),idle);
    EnableWindow(GetDlgItem(h,SaveText),idle && row);
    EnableWindow(GetDlgItem(h,GetCover),idle && s.can_fetch());
    EnableWindow(GetDlgItem(h,SaveImage),idle && s.image && s.image->thumbnail.image);
    EnableWindow(GetDlgItem(h,IDCANCEL),idle || !s.work->saving);
}
static void start(HWND h,Session &s,int cmd);
static void select_row(HWND h,Session &s,int i){
    s.selected=i;s.image.reset();
    auto row=s.match();
    SetDlgItemTextW(h,Preview,row?wide(row->text).c_str():L"");
    controls(h,s);
    if(!row){hint(h,s,L"Select a result");return;}
    if(!s.can_fetch()){
        hint(h,s,s.entry->artist?L"No JPEG photo":L"No release ID");
        notice(h,s.entry->artist?L"No JPEG on this page. Try another result or Search MusicBrainz.":
            L"Choose a MusicBrainz release to fetch a front cover.");
        return;
    }
    hint(h,s,s.entry->artist?L"Click for artist photo":L"Click for front cover");
    notice(h,L"Use the Fetch button or enable Preview art on selection. Saving is separate.");
    if(IsDlgButtonChecked(h,AutoArt)==BST_CHECKED)start(h,s,GetCover);
}
static void finish(HWND h,Session &s){
    auto job=std::move(s.work);
    if(job->saving){
        if(job->saved){
            s.changed=true;
            (job->provider==Provider::Cover?s.entry->has_image:s.entry->has_text)=true;
        }
    }else if(job->provider==Provider::Cover){
        if(job->thumbnail.image){
            s.image=job;
            if(!job->credit.empty() && s.match())
                SetDlgItemTextW(h,Preview,wide(job->credit+"\r\n\r\n"+s.match()->text).c_str());
        }
        hint(h,s,job->message);
    }else{
        s.rows=std::move(job->rows);
        hint(h,s,s.rows.empty()?L"No results":L"Select a result");
        for(auto &row:s.rows)SendDlgItemMessageW(h,List,LB_ADDSTRING,0,(LPARAM)wide(row.label).c_str());
    }
    if(!job->message.empty())notice(h,job->message);
    else if(!job->artist && job->provider==Provider::MusicBrainz)
        notice(h,L"Select an edition to preview its details. Some editions have no cover.");
    else notice(h,L"Select a result to preview the text before saving.");
    controls(h,s);
}
static void start(HWND h,Session &s,int cmd){
    if(s.work || s.current!=s.entry)return;
    auto job=std::make_shared<Job>();
    job->artist=s.entry->artist;
    string terms;
    fs::path file;
    bool replace=false;
    if(cmd==SearchMB || cmd==SearchWiki){
        auto artist=input(h,Credit),title=job->artist?wstring{}:input(h,Title);
        if((!artist.empty() && !public_name(artist)) || (job->artist?artist.empty():!public_name(title))){
            notice(h,L"Use public names only. Check for missing names, addresses, paths or private data.");return;
        }
        job->provider=cmd==SearchMB?Provider::MusicBrainz:Provider::Wikipedia;
        terms=query(job->provider,job->artist,utf8(artist),utf8(title));
        SendDlgItemMessageW(h,List,LB_RESETCONTENT,0,0);
        s.rows.clear();select_row(h,s,-1);
    }else{
        auto row=s.match();if(!row)return;
        if(cmd==GetCover){
            if(!s.can_fetch())return;
            job->provider=Provider::Cover;
            terms=job->artist?(row->artist_id.empty()?row->photo:row->artist_id):row->release;
            s.image.reset();
            SetDlgItemTextW(h,Preview,wide(row->text).c_str());
        }else{
            bool jpg=cmd==SaveImage;
            if(jpg && (!s.image || !s.image->thumbnail.image))return;
            job->saving=true;
            if(jpg){
                if(MessageBoxW(h,job->artist?L"Save this Commons JPG with its photo credit and license in The Archive?":
                       L"Keep this Cover Art Archive image offline only if you have permission. Save this JPG?",
                       job->artist?L"Save photo":L"Save cover",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
                job->provider=Provider::Cover;job->bytes=s.image->bytes;
            }else job->bytes.assign(row->text.begin(),row->text.end());
            replace=jpg?s.entry->has_image:s.entry->has_text;
            if(replace && MessageBoxW(h,L"Replace the existing offline copy in The Archive?",L"The Archive",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
            file=s.entry->file(jpg);
        }
    }
    if(s.current!=s.entry)return;
    if(!job->saving){
        if(!job->policy.capture()){
            hint(h,s,L"Network policy unavailable.");notice(h,s.hint);controls(h,s);return;
        }
        hint(h,s,cmd==GetCover?L"Loading image…":L"Searching…");
    }
    s.work=job;controls(h,s);
    notice(h,job->saving?L"Saving offline…":job->provider==Provider::Cover?
        L"Fetching image… Close to cancel.":L"Looking up metadata… Close to cancel.");
    try{
        std::thread([job,terms=std::move(terms),file=std::move(file),replace]{
            HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            try{
                if(job->saving){
                    LocalStorageAccess access;
                    job->saved=metadata_archive::allowed(access,file) && metadata_archive::store(access,file,job->bytes,replace);
                    job->message=job->saved?L"Saved in The Archive. Close to view the offline copy.":L"Could not save. Existing copies are unchanged.";
                }else if(job->provider==Provider::Cover){
                    if(job->artist)portrait(*job,terms);else cover(*job,terms);
                }
                else search(*job,terms);
            }catch(...){job->message=L"Metadata unavailable.";}
            if(SUCCEEDED(com))CoUninitialize();
            job->done=true;
        }).detach();
    }catch(...){s.work.reset();controls(h,s);hint(h,s,L"Could not start lookup.");notice(h,s.hint);}
}
static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(msg==WM_INITDIALOG)SetWindowLongPtrW(h,DWLP_USER,l);
    auto s=(Session*)GetWindowLongPtrW(h,DWLP_USER);
    if(!s)return FALSE;
    try{
        if(msg==WM_INITDIALOG){
            theme_dialog(h);
            for(int id:{Credit,Title})SendDlgItemMessageW(h,id,EM_SETLIMITTEXT,160,0);
            if(public_name(s->artist))SetDlgItemTextW(h,Credit,s->artist.c_str());
            if(s->entry->artist){
                for(int id:{(int)Title,5445})ShowWindow(GetDlgItem(h,id),SW_HIDE);
                SetDlgItemTextW(h,GetCover,L"Fetch artist photo");
                SetDlgItemTextW(h,Services,L"Photos use Wikimedia Commons. MusicBrainz matches also use Wikidata.");
            }else if(public_name(s->title))SetDlgItemTextW(h,Title,s->title.c_str());
            hint(h,*s,L"Select a result");
            controls(h,*s);notice(h,L"Search is optional. Your local library stays unchanged.");
            if(!SetTimer(h,1,100,nullptr))EndDialog(h,IDCANCEL);
            return TRUE;
        }
        if(msg==WM_TIMER && w==1){
            if(s->current!=s->entry){EndDialog(h,IDCANCEL);return TRUE;}
            if(s->work && s->work->done)finish(h,*s);
            return TRUE;
        }
        if(msg==WM_DRAWITEM && w==Picture){
            draw_art(*(DRAWITEMSTRUCT*)l,s->image?s->image->thumbnail.image:nullptr,s->hint.c_str());return TRUE;
        }
        if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(w)==IDCANCEL)){
            if(!s->work || !s->work->saving)EndDialog(h,IDCANCEL);
            return TRUE;
        }
        if(msg==WM_DESTROY){
            if(s->work)s->work->policy.cancelled=true;
            KillTimer(h,1);return TRUE;
        }
        if(msg==WM_COMMAND){
            int id=LOWORD(w);
            if(id==Picture && HIWORD(w)==STN_CLICKED && !s->image && s->can_fetch()){
                start(h,*s,GetCover);return TRUE;
            }
            if(id==AutoArt && HIWORD(w)==BN_CLICKED){
                if(IsDlgButtonChecked(h,AutoArt)==BST_CHECKED && s->can_fetch() && !s->image)start(h,*s,GetCover);
                return TRUE;
            }
            if(id==List && HIWORD(w)==LBN_SELCHANGE && !s->work){
                select_row(h,*s,(int)SendDlgItemMessageW(h,List,LB_GETCURSEL,0,0));return TRUE;
            }
            if((id==Title || id==Credit) && HIWORD(w)==EN_CHANGE && !s->work && !s->rows.empty()){
                SendDlgItemMessageW(h,List,LB_RESETCONTENT,0,0);s->rows.clear();select_row(h,*s,-1);return TRUE;
            }
            if((id==SearchMB || id==SearchWiki || id==GetCover || id==SaveText || id==SaveImage) && HIWORD(w)==BN_CLICKED){
                start(h,*s,id);return TRUE;
            }
            if(id==IDOK)return TRUE;
        }
    }catch(...){notice(h,L"Metadata unavailable.");}
    return FALSE;
}
static bool open(HWND owner,Session &s){
    DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(Window),owner,dialog,(LPARAM)&s);
    return s.changed;
}
}
