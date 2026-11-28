// SPDX-License-Identifier: GPL-3.0-or-later
static void icon_line(HDC dc,int x,int y,int a,int b){
    MoveToEx(dc,x,y,NULL);LineTo(dc,a,b);
}
static void icon_triangle(HDC dc,int x,int y,int direction){
    POINT pts[]={{x-5*direction,y-8},{x+7*direction,y},{x-5*direction,y+8}};
    Polygon(dc,pts,3);
}
static void transport_icon(HDC dc,int id,int x,int y,COLORREF ink){
    int saved=SaveDC(dc);
    HPEN pen=CreatePen(PS_SOLID,2,ink);SelectObject(dc,pen);
    SelectObject(dc,GetStockObject(DC_BRUSH));SetDCBrushColor(dc,ink);
    if(id==PLAY){
        wchar_t label[16];GetWindowTextW(pause_button,label,16);
        if(!wcscmp(label,L"Pause")){
            Rectangle(dc,x-7,y-7,x-3,y+8);Rectangle(dc,x+3,y-7,x+7,y+8);
        }else icon_triangle(dc,x,y,1);
    }else if(id==STOP)Rectangle(dc,x-6,y-6,x+7,y+7);
    else if(id==PREVIOUS || id==NEXT){
        int sign=id==NEXT?1:-1;
        icon_triangle(dc,x-sign,y,sign);icon_line(dc,x+8*sign,y-8,x+8*sign,y+9);
    }else if(id==ROULETTE){
        SelectObject(dc,GetStockObject(NULL_BRUSH));RoundRect(dc,x-9,y-9,x+10,y+10,5,5);
        SelectObject(dc,GetStockObject(DC_BRUSH));
        for(int i=-1;i<=1;i++)Ellipse(dc,x+4*i-1,y+4*i-1,x+4*i+2,y+4*i+2);
    }else if(id==SHUFFLE){
        POINT a[]={{x-10,y-5},{x-6,y-5},{x+4,y+5},{x+10,y+5}};
        POINT b[]={{x-10,y+5},{x-6,y+5},{x+4,y-5},{x+10,y-5}};
        Polyline(dc,a,4);Polyline(dc,b,4);
        for(int i=-5;i<=5;i+=10){icon_line(dc,x+7,y+i-3,x+10,y+i);icon_line(dc,x+10,y+i,x+7,y+i+3);}
    }else if(id==REPEAT){
        POINT a[]={{x-9,y-1},{x-9,y-5},{x+8,y-5},{x+5,y-8}};
        POINT b[]={{x+9,y+1},{x+9,y+5},{x-8,y+5},{x-5,y+8}};
        Polyline(dc,a,4);Polyline(dc,b,4);
        if(repeat_mode==REPEAT_ONE){icon_line(dc,x-2,y-1,x,y-3);icon_line(dc,x,y-3,x,y+3);}
    }
    RestoreDC(dc,saved);DeleteObject(pen);
}
static void add_transport_tips(void){
    HWND tips=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_ALWAYSTIP,
        CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,win,NULL,GetModuleHandleW(NULL),NULL);
    int ids[]={PREVIOUS,PLAY,STOP,NEXT,SHUFFLE,REPEAT,ROULETTE};
    for(unsigned i=0;tips && i<sizeof(ids)/sizeof(*ids);i++){
        TOOLINFOW t={sizeof(t)};t.hwnd=win;t.uFlags=TTF_IDISHWND|TTF_SUBCLASS;
        t.uId=(UINT_PTR)GetDlgItem(win,ids[i]);t.lpszText=LPSTR_TEXTCALLBACKW;
        SendMessageW(tips,TTM_ADDTOOLW,0,(LPARAM)&t);
    }
}
