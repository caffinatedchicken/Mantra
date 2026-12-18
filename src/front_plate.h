// SPDX-License-Identifier: GPL-3.0-or-later
#include <math.h>
#include "stream_lights.h"
typedef struct {const wchar_t *name;COLORREF metal,edge,lcd,ink;SkinPalette palette;} Face;
static const Face faces[]={
    {L"Analog Ritual",RGB(42,39,36),RGB(194,141,96),RGB(37,52,41),RGB(227,230,195),{215,96,28}},
    {L"Phosphor",RGB(22,32,25),RGB(103,176,125),RGB(9,27,17),RGB(169,238,172),{146,132,118}},
    {L"Obsidian",RGB(37,30,42),RGB(156,124,174),RGB(27,21,37),RGB(223,204,234),{271,281,264}},
    {L"Silver Disc",RGB(184,188,187),RGB(85,95,102),RGB(22,42,49),RGB(211,235,236),{204,194,211}}
};
static unsigned face_id;
static void quiet_frame(HWND h){
    HIGHCONTRASTW hc={sizeof(hc)};
    if(SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0) && (hc.dwFlags&HCF_HIGHCONTRASTON))return;
    COLORREF color=DWMWA_COLOR_NONE;
    DwmSetWindowAttribute(h,DWMWA_BORDER_COLOR,&color,sizeof(color));
}
static double record_angle;
static HFONT brand_font,lcd_font;
static void face_rect(HDC dc,RECT r,COLORREF color){
    SetDCBrushColor(dc,color);FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
}
#include "ambient_display.h"
static void face_ring(HDC dc,int x,int y,int radius,COLORREF fill,COLORREF edge){
    SelectObject(dc,GetStockObject(DC_BRUSH));SelectObject(dc,GetStockObject(DC_PEN));
    SetDCBrushColor(dc,fill);SetDCPenColor(dc,edge);Ellipse(dc,x-radius,y-radius,x+radius+1,y+radius+1);
}
static void face_text(HDC dc,RECT r,HFONT type,COLORREF ink,const wchar_t *text){
    SelectObject(dc,text_font?text_font:type);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,text_font?text_color:ink);
    DrawTextW(dc,text,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
}
#include "now_fields.h"
static RECT now_row(RECT r,enum NowField field){
    int w=r.right;
    if(r.bottom<70)return field==NOW_TITLE?(RECT){118,0,w-118,r.bottom}:(RECT){0};
    if(field==NOW_ARTIST)return (RECT){65,29,w-65,52};
    if(field==NOW_ALBUM)return (RECT){65,53,w-65,75};
    return (RECT){65,76,w-65,103};
}
static void now_menu(HWND,POINT);
static BOOL now_menu_command(WPARAM,LPARAM);
static BOOL draw_now_item(HWND,UINT,LPARAM);
static void paint_face(HDC dc,RECT r){
    const Face *f=&faces[face_id];int w=r.right,h=r.bottom;
    int saved=SaveDC(dc);
    face_rect(dc,r,f->metal);
    for(int y=2;y<h;y+=4){
        COLORREF c=f->metal;
        face_rect(dc,(RECT){1,y,w-1,y+1},RGB(GetRValue(c)+4,GetGValue(c)+4,GetBValue(c)+4));
    }
    face_rect(dc,(RECT){0,h-2,w,h},f->edge);
    face_ring(dc,31,h/2,22,RGB(24,23,24),f->edge);
    for(int radius=18;radius>=10;radius-=4)face_ring(dc,31,h/2,radius,RGB(28,28,29),RGB(63,61,62));
    face_ring(dc,31,h/2,7,f->edge,f->edge);
    face_ring(dc,31+(int)(5*cos(record_angle)),h/2+(int)(5*sin(record_angle)),1,RGB(29,26,24),RGB(29,26,24));
    BOOL compact=h<70;
    COLORREF accent=skin_color(skin.display,85,188,f->edge);
    if(compact){
        paint_ambient(dc,r,f->metal,accent);
        face_text(dc,now_row(r,NOW_TITLE),brand_font,face_id==3?RGB(25,31,35):RGB(241,226,201),*display_title?display_title:f->name);
    }else{
        face_text(dc,(RECT){58,0,w-58,26},brand_font,face_id==3?RGB(25,31,35):RGB(241,226,201),L"M A N T R A");
        RECT lcd={62,27,w-15,h-5};face_rect(dc,lcd,f->lcd);
        paint_ambient(dc,r,f->lcd,accent);
        face_text(dc,now_row(r,NOW_ARTIST),font,f->ink,display_artist);
        face_text(dc,now_row(r,NOW_ALBUM),lcd_font,f->ink,display_album);
        face_text(dc,now_row(r,NOW_TITLE),brand_font,f->ink,*display_title?display_title:f->name);
        for(int y=lcd.top+1;face_id==1 && y<lcd.bottom;y+=4){
            SetPixelV(dc,lcd.left+3,y,f->edge);SetPixelV(dc,lcd.right-4,y,f->edge);
        }
    }
    int state=stream_light_state();
    if(state!=LINK_IDLE){
        Lamps lamps=stream_lamps(state);
        COLORREF colors[]={RGB(90,92,88),RGB(110,203,132),RGB(221,93,83),RGB(212,168,96)};
        int y=compact?h/2:13;
        for(int i=0;i<2;i++){
            int x=w-118+i*58;
            face_ring(dc,x,y,4,colors[i?lamps.second:lamps.first],RGB(56,54,49));
            face_text(dc,(RECT){x+5,y-12,x+54,y+12},lcd_font,face_id==3?RGB(25,31,35):f->ink,i?lamps.tls:lamps.link);
        }
    }
    RestoreDC(dc,saved);
}

static void tick_lights(void){
    static int previous=LINK_IDLE;
    int state=stream_light_state();
    if(state==previous || !front_plate)return;
    previous=state;
    RECT r;GetClientRect(front_plate,&r);r.left=r.right-124;
    InvalidateRect(front_plate,&r,FALSE);
}
static void tick_record(void){
    if(!front_plate || !thread || IsIconic(win))return;

    static ULONGLONG previous_frame;
    static unsigned generation;
    AcquireSRWLockShared(&job.progress_lock);
    ULONGLONG frame=job.progress_frame;unsigned rate=job.progress_rate;
    ReleaseSRWLockShared(&job.progress_lock);
    BOOL motion=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&motion,0);
    if(motion && thread && rate && generation==job.generation && frame>previous_frame && !job.paused){
        record_angle=fmod(record_angle+3.49*(frame-previous_frame)/rate,6.2831853);
        RECT r;GetClientRect(front_plate,&r);
        RECT disc={6,r.bottom/2-25,57,r.bottom/2+26};
        InvalidateRect(front_plate,&disc,FALSE);
    }
    generation=job.generation;previous_frame=frame;
}

static LRESULT CALLBACK face_window(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
    if(msg==WM_COMMAND && now_menu_command(wp,lp))return TRUE;
    if(msg==WM_CONTEXTMENU){
        POINT pt={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        if(lp!=-1)now_menu(h,pt);
        return 0;
    }
    if((msg==WM_DRAWITEM || msg==WM_MEASUREITEM) && draw_now_item(h,msg,lp))return TRUE;
    if(msg==WM_SIZE){InvalidateRect(h,NULL,FALSE);return 0;}
    if(msg==WM_ERASEBKGND)return TRUE;
    if(msg==WM_PAINT){
        PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);
        int x=ps.rcPaint.left,y=ps.rcPaint.top,w=ps.rcPaint.right-x,height=ps.rcPaint.bottom-y;
        if(w>0 && height>0){
            HDC mem=CreateCompatibleDC(dc);
            HBITMAP image=mem?CreateCompatibleBitmap(dc,w,height):NULL;
            if(image){
                HGDIOBJ old=SelectObject(mem,image);SetViewportOrgEx(mem,-x,-y,NULL);
                paint_face(mem,r);
                BitBlt(dc,x,y,w,height,mem,x,y,SRCCOPY);
                SelectObject(mem,old);DeleteObject(image);
            }else paint_face(dc,r);
            if(mem)DeleteDC(mem);
        }
        EndPaint(h,&ps);return 0;
    }
    if(msg==WM_PRINTCLIENT){RECT r;GetClientRect(h,&r);paint_face((HDC)wp,r);return 0;}
    return DefSubclassProc(h,msg,wp,lp);
}
