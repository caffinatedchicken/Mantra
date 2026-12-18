// SPDX-License-Identifier: GPL-3.0-or-later
namespace forge_lookup {
static void draw_art(DRAWITEMSTRUCT &d,HBITMAP art,const wchar_t *empty){
    auto dc=d.hDC;RECT r=d.rcItem;
    SetDCBrushColor(dc,theme_surface());FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    if(!art){
        SetTextColor(dc,theme_ink());SetBkMode(dc,TRANSPARENT);
        DrawTextW(dc,empty,-1,&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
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

enum {Fetch=5430,Window,Credit,Title,SearchMB,SearchWiki,List,Preview,Picture,SaveText,GetCover,SaveImage,Notice};
#include "metadata_fetch.inc"
struct Session {
    const std::shared_ptr<metadata_archive::Entry> &current;
    std::shared_ptr<metadata_archive::Entry> entry;
    wstring artist,title;
    Results rows;
    int selected=-1;
    std::shared_ptr<Job> work,image;
    bool changed=false;
    const Result *match()const{return selected>=0 && (size_t)selected<rows.size()?&rows[selected]:nullptr;}
};
static void notice(HWND h,const wstring &s){SetDlgItemTextW(h,Notice,s.c_str());}
static void controls(HWND h,const Session &s){
    bool idle=!s.work;
    auto row=s.match();
    for(int id:{Credit,Title,SearchMB,SearchWiki,List})EnableWindow(GetDlgItem(h,id),idle);
    EnableWindow(GetDlgItem(h,SaveText),idle && row);
    EnableWindow(GetDlgItem(h,GetCover),idle && row && !row->release.empty());
    EnableWindow(GetDlgItem(h,SaveImage),idle && s.image && s.image->thumbnail.image);
    EnableWindow(GetDlgItem(h,IDCANCEL),idle || !s.work->saving);
}
static void select_row(HWND h,Session &s,int i){
    s.selected=i;s.image.reset();
    auto row=s.match();
    SetDlgItemTextW(h,Preview,row?wide(row->text).c_str():L"");
    InvalidateRect(GetDlgItem(h,Picture),nullptr,TRUE);
    notice(h,row && !row->release.empty()?L"Fetch front cover sends this release ID to Cover Art Archive and Internet Archive.":L"Nothing is saved until you choose Save.");
    controls(h,s);
}
static void finish(HWND h,Session &s){
    auto job=std::move(s.work);
    if(job->saving){
        if(job->saved){
            s.changed=true;
            (job->provider==Provider::Cover?s.entry->has_image:s.entry->has_text)=true;
        }
    }else if(job->provider==Provider::Cover){
        if(job->thumbnail.image)s.image=job;
        InvalidateRect(GetDlgItem(h,Picture),nullptr,TRUE);
    }else{
        s.rows=std::move(job->rows);
        for(auto &row:s.rows)SendDlgItemMessageW(h,List,LB_ADDSTRING,0,(LPARAM)wide(row.label).c_str());
    }
    if(!job->message.empty())notice(h,job->message);
    else if(!job->artist && job->provider==Provider::MusicBrainz)
        notice(h,L"Select your edition, then choose Fetch front cover. Artwork downloads separately.");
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
            if(row->release.empty())return;
            job->provider=Provider::Cover;terms=row->release;
            s.image.reset();InvalidateRect(GetDlgItem(h,Picture),nullptr,TRUE);
        }else{
            bool jpg=cmd==SaveImage;
            if(jpg && (!s.image || !s.image->thumbnail.image))return;
            job->saving=true;
            if(jpg){
                if(MessageBoxW(h,L"Keep this Cover Art Archive image offline only if you have permission. Save this JPG?",
                       L"Save cover",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
                job->provider=Provider::Cover;job->bytes=s.image->bytes;
            }else job->bytes.assign(row->text.begin(),row->text.end());
            replace=jpg?s.entry->has_image:s.entry->has_text;
            if(replace && MessageBoxW(h,L"Replace the existing offline copy in The Archive?",L"The Archive",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
            file=s.entry->file(jpg);
        }
    }
    if(s.current!=s.entry)return;
    if(!job->saving && !job->policy.capture()){notice(h,L"Network policy unavailable.");return;}
    s.work=job;controls(h,s);
    notice(h,job->saving?L"Saving offline…":job->provider==Provider::Cover?
        L"Fetching cover… Close to cancel.":L"Looking up metadata… Close to cancel.");
    try{
        std::thread([job,terms=std::move(terms),file=std::move(file),replace]{
            HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
            try{
                if(job->saving){
                    LocalStorageAccess access;
                    job->saved=metadata_archive::allowed(access,file) && metadata_archive::store(access,file,job->bytes,replace);
                    job->message=job->saved?L"Saved in The Archive. Close to view the offline copy.":L"Could not save. Existing copies are unchanged.";
                }else if(job->provider==Provider::Cover)cover(*job,terms);
                else search(*job,terms);
            }catch(...){job->message=L"Metadata unavailable.";}
            if(SUCCEEDED(com))CoUninitialize();
            job->done=true;
        }).detach();
    }catch(...){s.work.reset();controls(h,s);notice(h,L"Could not start lookup.");}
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
                for(int id:{(int)Title,5445,(int)GetCover,(int)SaveImage})ShowWindow(GetDlgItem(h,id),SW_HIDE);
            }else if(public_name(s->title))SetDlgItemTextW(h,Title,s->title.c_str());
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
            auto row=s->match();
            auto hint=row && !row->release.empty()?L"Fetch front cover":L"";
            draw_art(*(DRAWITEMSTRUCT*)l,s->image?s->image->thumbnail.image:nullptr,hint);return TRUE;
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
