/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

static const int eq_width=394,eq_height=251;
static void eq_place(HWND h,int id,int x,int y,int w,int height){
    RECT r;GetClientRect(h,&r);
    int left=MulDiv(x,r.right,eq_width),top=MulDiv(y,r.bottom,eq_height);
    MoveWindow(GetDlgItem(h,id),left,top,MulDiv(x+w,r.right,eq_width)-left,
               MulDiv(y+height,r.bottom,eq_height)-top,TRUE);
}
static void eq_layout(HWND h){
    eq_place(h,4901,8,7,90,15);eq_place(h,4950,102,7,90,15);
    eq_place(h,4951,197,8,188,12);eq_place(h,4960,8,25,378,62);
    eq_place(h,4902,8,91,117,146);eq_place(h,4903,129,91,38,16);
    eq_place(h,4952,170,91,40,16);eq_place(h,4953,213,91,40,16);
    eq_place(h,4954,256,91,40,16);eq_place(h,4955,299,91,40,16);
    eq_place(h,4904,342,91,44,16);
    for(int i=1;i<=EQ_BANDS;i++){
        int x=7+(i-1)*38;
        eq_place(h,4970+i,x,113,37,12);eq_place(h,4910+i,x+7,127,23,71);
        eq_place(h,4930+i,x,200,37,12);
    }
    eq_place(h,4970,8,226,40,14);eq_place(h,4910,52,224,182,17);
    eq_place(h,4930,240,226,50,14);eq_place(h,IDOK,332,223,54,18);
}
static LRESULT CALLBACK eq_slider(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    if(msg==WM_LBUTTONDBLCLK){
        SendMessageW(h,TBM_SETPOS,TRUE,0);
        SendMessageW(GetParent(h),WM_HSCROLL,0,(LPARAM)h);return 0;
    }
    return DefSubclassProc(h,msg,wp,lp);
}
static void eq_plot(const DRAWITEMSTRUCT *draw,unsigned rate){
    HDC dc=draw->hDC;RECT box=draw->rcItem;
    const Face *face=&faces[face_id];
    face_rect(dc,box,skin_color(skin.display,25,48,face->lcd));
    int width=box.right-box.left,height=box.bottom-box.top;
    if(width<2 || height<2)return;
    EqStage stage;eq_configure(&stage,&job.eq,rate);
    int saved=SaveDC(dc);
    HFONT type=(HFONT)SendMessageW(GetParent(draw->hwndItem),WM_GETFONT,0,0);
    SelectObject(dc,text_font?text_font:type);
    SIZE label;GetTextExtentPoint32W(dc,L"+12 dB ",7,&label);
    int left=label.cx+3;
    width-=left;
    if(width<2){RestoreDC(dc,saved);return;}
    SetTextColor(dc,theme_ink());SetBkMode(dc,TRANSPARENT);
    SelectObject(dc,GetStockObject(DC_PEN));
    SetDCPenColor(dc,SKIN_ACTIVE);
    for(int i=1;i<4;i++){
        int y=height*i/4;
        const wchar_t *label_text=i==1?L"+12 dB":i==2?L"0 dB":L"-12 dB";
        TextOutW(dc,3,y-label.cy/2,label_text,(int)wcslen(label_text));
        MoveToEx(dc,left,y,NULL);LineTo(dc,left+width,y);
    }
    double last=fmin(20000,rate*0.499),span=log(last/20);
    for(int i=0;i<EQ_BANDS && eq_hz[i]<last;i++){
        int x=(int)(log(eq_hz[i]/20)/span*(width-1));
        MoveToEx(dc,left+x,0,NULL);LineTo(dc,left+x,height);
    }
    SetDCPenColor(dc,theme_ink());
    for(int x=0;x<width;x++){
        double hz=20*exp(span*x/(width-1));
        double db=job.eq.enabled?eq_response_db(&stage,hz,rate):0;
        int y=(int)lround((0.5-fmin(24,fmax(-24,db))/48)*(height-1));
        if(x==0)MoveToEx(dc,left+x,y,NULL);else LineTo(dc,left+x,y);
    }
    RestoreDC(dc,saved);
}
static void eq_draw_preset(const DRAWITEMSTRUCT *draw){
    if(draw->itemID==(UINT)-1)return;
    wchar_t name[128];SendMessageW(draw->hwndItem,CB_GETLBTEXT,draw->itemID,(LPARAM)name);
    HDC dc=draw->hDC;RECT r=draw->rcItem;int saved=SaveDC(dc);
    face_rect(dc,r,(draw->itemState&ODS_SELECTED)?SKIN_ACTIVE:SKIN_PANEL);
    r.left+=4;SetTextColor(dc,theme_ink());SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,name,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
    if(draw->itemState&ODS_FOCUS)DrawFocusRect(dc,&draw->rcItem);
    RestoreDC(dc,saved);
}
static BOOL eq_draw_slider(HWND h,NMCUSTOMDRAW *draw){
    LRESULT result=CDRF_DODEFAULT;
    if(draw->dwDrawStage==CDDS_PREPAINT)result=CDRF_NOTIFYITEMDRAW;
    else if(draw->dwDrawStage==CDDS_ITEMPREPAINT){
        RECT r=draw->rc;
        if(draw->dwItemSpec==TBCD_CHANNEL || draw->dwItemSpec==TBCD_THUMB){
            SetDCBrushColor(draw->hdc,draw->dwItemSpec==TBCD_CHANNEL?SKIN_PANEL:
                            skin_color(skin.button,64,100,theme_ink()));
            FillRect(draw->hdc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
            if(draw->dwItemSpec==TBCD_THUMB)FrameRect(draw->hdc,&r,(HBRUSH)GetStockObject(GRAY_BRUSH));
            result=CDRF_SKIPDEFAULT;
        }
    }
    SetWindowLongPtrW(h,DWLP_MSGRESULT,result);return TRUE;
}
