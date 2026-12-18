// SPDX-License-Identifier: GPL-3.0-or-later
// Included only by lyrics.cpp. Protected playback never instantiates WebView2.
#include <commctrl.h>
#include "share_stream.h"
#include "lyrics_fetch.h"

namespace living {
constexpr int fetchID=5601,skinID=5602,blurID=5603;
struct View {
    HWND h=nullptr,fetchButton=nullptr,skinButton=nullptr,slider=nullptr;
    ShieldRoute route;
    GUID adapter;
    Track track;
    bool tagged=false,skin=false,asking=false;
    int blur=24,active=-1,scroll=0;
    unsigned revision=0,position=0;
    struct Row {int index,top,bottom;};
    std::vector<Row> visible;
    Page page;
    wstring status;
    std::shared_ptr<Lookup> work;
    std::vector<BYTE> art,background;
    COLORREF accent=0;
    View(ShieldRoute mode,GUID guid):route(mode),adapter(guid){}
    void cancel(){
        if(work)work->policy.cancelled=true;
        ++revision;
    }
    void captionLine(){
        wstring caption=L"MANTRA · Lyrics · ";
        caption+=route==ROUTE_CLUCKIFY?L"CLUCKIFY":L"ChickenShield";
        if(!page.lines.empty() || (work && !work->policy.cancelled))caption+=L" · "+status;
        if(page.duration && active>=0)
            caption+=L" "+std::to_wstring(active+1)+L"/"+std::to_wstring(page.lines.size())+L" · Click a line to adjust";
        SetWindowTextW(h,caption.c_str());
    }
    void update(){
        visible.clear();
        bool ok=tagged && track.valid();
        EnableWindow(fetchButton,ok && !work && !asking);
        captionLine();
        InvalidateRect(h,nullptr,FALSE);
    }
    bool create(HWND hwnd){
        h=hwnd;
        auto control=[&](LPCWSTR type,LPCWSTR title,int id,DWORD style){
            HWND item=CreateWindowExW(0,type,title,WS_VISIBLE|WS_CHILD|WS_TABSTOP|style,0,0,1,1,h,
                                     (HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
            SendMessageW(item,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),FALSE);
            return item;
        };
        fetchButton=control(L"BUTTON",L"Fetch LRCLIB…",fetchID,WS_DISABLED);
        skinButton=control(L"BUTTON",L"Use skin",skinID,0);
        slider=control(TRACKBAR_CLASSW,L"Background blur",blurID,TBS_NOTICKS);
        SendMessageW(slider,TBM_SETRANGE,FALSE,MAKELONG(0,48));
        SendMessageW(slider,TBM_SETPOS,TRUE,blur);
        status=L"Play a track to look up lyrics.";
        return fetchButton && skinButton && slider;
    }
    void change(Track next,bool hasTitle){
        cancel();
        track=std::move(next);tagged=hasTitle;
        art.clear();background.clear();page={};active=-1;scroll=0;
        status=track.title.empty()?L"Play a track to look up lyrics.":
            tagged && track.valid()?L"Choose Fetch LRCLIB to review this track.":
            L"Lookup needs public artist and title tags. Check the album tag too.";
        update();
    }
    void start(){
        if(asking || work || !tagged || !track.valid())return;
        auto id=revision;
        wstring info=L"Send the following tags to lrclib.net for this track only?\n\nArtist: "+track.artist+
                     L"\nTitle: "+track.title;
        if(!track.album.empty())info+=L"\nAlbum: "+track.album;
        if(track.seconds)info+=L"\nDuration: "+std::to_wstring(track.seconds)+L" s";
        info+=route==ROUTE_CLUCKIFY?L"\n\nVia CLUCKIFY (127.0.0.1:3687)":L"\n\nVia the selected ChickenShield adapter";
        asking=true;
        int choice=MessageBoxW(h,info.c_str(),L"Send to LRCLIB?",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2);
        asking=false;
        if(!h)return;
        // The confirmation pumps messages. Never apply consent to a new song.
        if(choice!=IDYES || id!=revision){update();return;}
        page={};scroll=0;active=-1;
        try{
            auto job=std::make_shared<Lookup>();
            job->policy.adapter=adapter;job->policy.route=route;
            GUID now{};
            auto current=shield_route(&now);
            if(!job->policy.permits(now,current)){
                status=L"Network settings changed. Close and reopen Lyrics.";update();return;
            }
            std::thread([job,song=track]{
                try{job->status=job->fetch(song);}catch(...){}
                job->done=true;
            }).detach();
            work=job;status=L"Looking up lyrics…";
        }catch(...){status=L"Could not start lookup.";}
        update();
    }
    void tick(unsigned ms){
        if(work && work->done){
            if(!work->policy.cancelled){
                page=std::move(work->page);
                status=work->status.empty()?L"Lookup failed.":work->status;
            }
            work.reset();update();
        }
        position=ms;
        int next=page.index(ms);
        if(next!=active){
            active=next;
            if(page.duration)captionLine();
            InvalidateRect(h,nullptr,FALSE);
        }
    }
    void backdrop(){
        background.clear();
        if(art.empty())return;
        // A light highlight from the most saturated cover colour.
        int best=-1;
        for(size_t i=0;i<art.size();i+=4){
            int b=art[i],g=art[i+1],r=art[i+2];
            int score=std::max({b,g,r})-std::min({b,g,r});
            if(score>best){best=score;accent=RGB(155+r*100/255,155+g*100/255,155+b*100/255);}
        }
        if(!blur || skin)return;
        background=art;
        std::vector<BYTE> temp(art.size());
        for(int stride:{4,1024}){
            for(int y=0;y<256;++y)for(int c=0;c<3;++c){
                int base=y*(stride==4?1024:4)+c,sum=0;
                for(int i=0;i<blur;++i)sum+=background[base+i*stride];
                for(int x=0;x<256;++x){
                    int left=x-blur,right=x+blur;
                    if(right<256)sum+=background[base+right*stride];
                    if(left>0)sum-=background[base+(left-1)*stride];
                    int value=sum/(std::min(255,right)-std::max(0,left)+1);
                    temp[base+x*stride]=BYTE(stride==4?value:8+value/5);
                }
            }
            background.swap(temp);
        }
    }
    void selectLine(int index){
        page.align(index,position);
        tick(position);
    }
    void move(int delta){
        if(page.timed || page.lines.empty())return;
        if(page.duration){
            selectLine(std::clamp(active+delta,0,int(page.lines.size())-1));
            return;
        }
        scroll=std::clamp(scroll+delta,0,int(page.lines.size())-1);
        InvalidateRect(h,nullptr,FALSE);
    }
    void draw(HDC dc,int width,int height){
        auto image=[&](const std::vector<BYTE> &pixels,int x,int y,int side){
            BITMAPINFO info{};
            auto &a=info.bmiHeader;a.biSize=sizeof(a);a.biWidth=256;a.biHeight=-256;
            a.biPlanes=1;a.biBitCount=32;
            SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,nullptr);
            StretchDIBits(dc,x,y,side,side,0,0,256,256,pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
        };
        bool album=!skin && !art.empty();
        COLORREF ink=album?RGB(245,245,249):theme_ink(),bg=album?RGB(15,15,20):theme_background();
        RECT frame{0,0,width,height};
        HBRUSH brush=CreateSolidBrush(bg);FillRect(dc,&frame,brush);DeleteObject(brush);
        if(!background.empty()){
            int side=std::max(width,height);
            image(background,(width-side)/2,(height-side)/2,side);
        }
        int side=art.empty()?0:std::min(200,height/4);
        if(side)image(art,(width-side)/2,16,side);
        SetBkMode(dc,TRANSPARENT);
        LOGFONTW font{};theme_type(&font);
        font.lfHeight=-17;
        HFONT normal=CreateFontIndirectW(&font);
        font.lfHeight=-22;font.lfWeight=FW_BOLD;
        HFONT bold=CreateFontIndirectW(&font);
        auto old=SelectObject(dc,normal);
        auto label=[&](const wstring &s,RECT r,bool big=false){
            SelectObject(dc,big?bold:normal);SetTextColor(dc,ink);
            DrawTextW(dc,s.c_str(),-1,&r,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
        };
        label(track.title.empty()?L"Lyrics":track.title,{14,side+24,width-14,side+55},true);
        label(track.artist+(track.album.empty()?L"":L"  ·  "+track.album),{14,side+56,width-14,side+80});
        label(L"Blur",{235,height-44,290,height-12});
        int top=side+96,bottom=height-58;
        int saved=SaveDC(dc);IntersectClipRect(dc,14,top,width-14,bottom);
        visible.clear();
        auto line=[&](int index,int y,bool above){
            const auto &s=index<0?status:page.lines[index].text;
            bool current=index>=0 && index==active;
            SelectObject(dc,current?bold:normal);
            UINT flags=DT_CENTER|DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL;
            RECT r{24,0,width-24,0};
            int size=std::max(22,DrawTextW(dc,s.c_str(),-1,&r,flags|DT_CALCRECT));
            if(above)y-=size+12;
            else if(current)y-=std::min(size,bottom-top)/2;
            if(current){
                auto brush=CreateSolidBrush(album?accent:ink);
                auto oldBrush=SelectObject(dc,brush);
                auto oldPen=SelectObject(dc,GetStockObject(NULL_PEN));
                RoundRect(dc,14,y-5,width-14,y+size+5,12,12);
                SelectObject(dc,oldPen);SelectObject(dc,oldBrush);DeleteObject(brush);
            }
            if(page.duration)visible.push_back({index,std::max(top,y-6),std::min(bottom,y+size+6)});
            SetTextColor(dc,current?bg:ink);
            r={24,y,width-24,y+size};
            DrawTextW(dc,s.c_str(),-1,&r,flags);
            return Row{index,y,y+size+12};
        };
        if(page.lines.empty())line(-1,(top+bottom)/2-24,false);
        else{
            int start=page.follows()?std::max(0,active):scroll;
            auto middle=line(start,page.follows()?(top+bottom)/2:top,false);
            for(int i=start-1,y=middle.top;page.follows() && i>=0 && y>top;--i)y=line(i,y,true).top;
            for(int i=start+1,y=middle.bottom;i<int(page.lines.size()) && y<bottom;++i)y=line(i,y,false).bottom;
        }
        RestoreDC(dc,saved);SelectObject(dc,old);DeleteObject(normal);DeleteObject(bold);
    }
    LRESULT message(UINT msg,WPARAM w,LPARAM l){
        switch(msg){
        case WM_GETMINMAXINFO:((MINMAXINFO*)l)->ptMinTrackSize={430,470};return 0;
        case WM_SIZE:{
            int y=HIWORD(l)-43;
            MoveWindow(fetchButton,14,y,120,30,TRUE);MoveWindow(skinButton,144,y,90,30,TRUE);
            MoveWindow(slider,290,y,std::max(1,int(LOWORD(l))-305),30,TRUE);
            InvalidateRect(h,nullptr,FALSE);return 0;
        }
        case WM_COMMAND:
            if(LOWORD(w)==fetchID)start();
            if(LOWORD(w)==skinID){
                skin=!skin;SetWindowTextW(skinButton,skin?L"Use album":L"Use skin");
                EnableWindow(slider,!skin);backdrop();InvalidateRect(h,nullptr,FALSE);
            }
            return 0;
        case WM_HSCROLL:
            blur=int(SendMessageW(slider,TBM_GETPOS,0,0));backdrop();InvalidateRect(h,nullptr,FALSE);return 0;
        case WM_LBUTTONDOWN:{
            int y=short(HIWORD(l));
            for(auto row:visible)if(row.top<=y && y<row.bottom){
                SetFocus(h);selectLine(row.index);break;
            }
            return 0;
        }
        case WM_MOUSEWHEEL:move(-(page.duration?1:3)*GET_WHEEL_DELTA_WPARAM(w)/WHEEL_DELTA);return 0;
        case WM_KEYDOWN:
            if(w==VK_UP || w==VK_DOWN)move(w==VK_UP?-1:1);
            if(w==VK_PRIOR || w==VK_NEXT)move(w==VK_PRIOR?-6:6);
            return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{
            PAINTSTRUCT ps;HDC target=BeginPaint(h,&ps);
            RECT r;GetClientRect(h,&r);
            HDC dc=CreateCompatibleDC(target);HBITMAP buffer=CreateCompatibleBitmap(target,r.right,r.bottom);
            if(dc && buffer){
                auto old=SelectObject(dc,buffer);draw(dc,r.right,r.bottom);
                BitBlt(target,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);SelectObject(dc,old);
            }
            DeleteObject(buffer);DeleteDC(dc);EndPaint(h,&ps);return 0;
        }
        }
        return DefWindowProcW(h,msg,w,l);
    }
};
}
