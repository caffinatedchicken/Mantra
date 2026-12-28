// SPDX-License-Identifier: GPL-3.0-or-later
// Native UI Beaking: bundled static art + bounded, audio-reactive layers.
// No WebView, external assets, scripts, media generation or network interface.
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shlwapi.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>
#include <initializer_list>
#include <cwchar>
#include "temple_view.h"
#include "temple_meter.h"
#include "temple_skins.h"

namespace {
using namespace Gdiplus;
constexpr float pi=3.14159265359f;
Color gold(255,230,179,93), pale(255,250,231,191), muted(255,183,161,131);
Color purple(255,177,106,237);
unsigned active_skin=TEMPLE_SKIN_GOLD;
HWND temple_window=nullptr, temple_owner=nullptr;
ULONG_PTR gdip=0;
std::unique_ptr<Bitmap> backdrop,canvas;
TemplePlayback player{};
TempleLevels levels{},target{};
BYTE pcm[TEMPLE_SAMPLES*2];
unsigned seen=0,rate=0;
ULONGLONG updated=0,last_samples=0;
bool fullscreen=false,motion=true,volume_drag=false;
int focus_channel=-1;
float drag_y=0;
unsigned drag_volume=0;
WINDOWPLACEMENT previous{sizeof(previous)};
LONG_PTR previous_style=0;

// All clears and scaling happen in an off-screen device-sized DIB. The
// window DC is written exactly once per paint, never cleared between frames.
struct PresentSurface {
    HDC dc=nullptr;
    HBITMAP bitmap=nullptr;
    HGDIOBJ original=nullptr;
    unsigned width=0,height=0,failed_w=0,failed_h=0;
    void reset(){
        if(dc&&original)SelectObject(dc,original);
        if(bitmap)DeleteObject(bitmap);
        if(dc)DeleteDC(dc);
        dc=nullptr;bitmap=nullptr;original=nullptr;width=height=0;
    }
    bool ensure(HDC reference,unsigned w,unsigned h){
        if(dc&&width==w&&height==h)return true;
        if(!temple_surface_ok(w,h)||(failed_w==w&&failed_h==h))return false;
        reset();
        dc=CreateCompatibleDC(reference);
        BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=(LONG)w;info.bmiHeader.biHeight=-(LONG)h;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        void *pixels=nullptr;
        if(dc)bitmap=CreateDIBSection(reference,&info,DIB_RGB_COLORS,&pixels,nullptr,0);
        if(bitmap)original=SelectObject(dc,bitmap);
        if(!dc||!bitmap||!pixels||!original||original==HGDI_ERROR){
            if(original==HGDI_ERROR)original=nullptr;
            reset();failed_w=w;failed_h=h;return false;
        }
        width=w;height=h;failed_w=failed_h=0;return true;
    }
    ~PresentSurface(){reset();}
} present;

enum TempleHit hovered=TEMPLE_NONE;

Color rgb_color(BYTE a,uint32_t rgb){return Color(a,(BYTE)(rgb>>16),(BYTE)(rgb>>8),(BYTE)rgb);}
Color tinted(BYTE a,BYTE r,BYTE g,BYTE b){
    return rgb_color(a,temple_skin_tint(active_skin,((uint32_t)r<<16)|((uint32_t)g<<8)|b));
}
Color color(BYTE r,BYTE g,BYTE b){return tinted(255,r,g,b);}
void update_palette(unsigned skin){
    active_skin=skin;
    gold=color(230,179,93);pale=color(250,231,191);muted=color(183,161,131);
    purple=color(177,106,237);
}
RectF bounds(TempleRect r){return RectF(r.x,r.y,r.w,r.h);}
void path_round(GraphicsPath&path,RectF r,float radius){
    float d=2*std::min(radius,std::min(r.Width,r.Height)*.5f);
    path.AddArc(r.X,r.Y,d,d,180,90);
    path.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
    path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);
    path.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
    path.CloseFigure();
}
void panel(Graphics&g,RectF r,float radius,Color top,Color bottom,Color edge,float width=1){
    GraphicsPath shape;path_round(shape,r,radius);
    LinearGradientBrush fill(r,top,bottom,LinearGradientModeVertical);
    g.FillPath(&fill,&shape);
    Pen rim(edge,width);g.DrawPath(&rim,&shape);
}
void ellipse(Graphics&g,float x,float y,float radius,Color top,Color bottom){
    if(radius<=0)return;
    RectF r(x-radius,y-radius,radius*2,radius*2);
    LinearGradientBrush fill(r,top,bottom,LinearGradientModeVertical);
    g.FillEllipse(&fill,r);
}
void ring(Graphics&g,float x,float y,float radius,Color c,float width=1){
    Pen pen(c,width);g.DrawEllipse(&pen,x-radius,y-radius,radius*2,radius*2);
}
void line(Graphics&g,Color c,float width,float x1,float y1,float x2,float y2){
    Pen p(c,width);p.SetStartCap(LineCapRound);p.SetEndCap(LineCapRound);
    g.DrawLine(&p,x1,y1,x2,y2);
}
void text(Graphics&g,const wchar_t*s,RectF r,float size,Color c,
          StringAlignment align=StringAlignmentNear,bool serif=false,bool bold=false){
    Font f(serif?L"Georgia":L"Segoe UI",size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    SolidBrush brush(c);
    StringFormat format;format.SetAlignment(align);format.SetLineAlignment(StringAlignmentCenter);
    format.SetFormatFlags(StringFormatFlagsNoWrap);format.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(s,-1,&f,r,&format,&brush);
}
void screw(Graphics&g,float x,float y){
    ellipse(g,x,y,4.4f,color(186,142,69),color(43,27,17));
    line(g,color(36,24,16),1,x-2.6f,y+2.6f,x+2.6f,y-2.6f);
}
PointF polar(float x,float y,float r,float a){return PointF(x+r*cosf(a),y+r*sinf(a));}
void radial_line(Graphics&g,float x,float y,float r1,float r2,float angle,Color c,float width){
    auto a=polar(x,y,r1,angle),b=polar(x,y,r2,angle);line(g,c,width,a.X,a.Y,b.X,b.Y);
}
void small_button(Graphics&g,TempleHit id,const wchar_t*label){
    auto r=bounds(temple_rect(id));bool hot=hovered==id;
    panel(g,r,11,hot?color(69,44,74):tinted(232,33,23,29),color(17,12,17),hot?gold:color(118,81,46));
    text(g,label,r,14,hot?pale:muted,StringAlignmentCenter);
}
void roulette_card(Graphics&g,TempleViewport v){
    RectF r=bounds(temple_roulette_rect(v));bool hot=hovered==TEMPLE_ROULETTE;
    panel(g,r,13,hot?color(67,39,71):color(38,25,34),color(17,12,17),hot?gold:color(137,91,47),1.6f);
    float x=r.X+r.Width/2,y=r.Y+37;
    ellipse(g,x,y,23,color(78,52,55),color(22,14,24));
    ring(g,x,y,23,gold,1.8f);ring(g,x,y,17,muted,1);
    for(int i=0;i<8;i++)radial_line(g,x,y,6,17,i*pi/4,i%2?purple:gold,2);
    ellipse(g,x,y,6,color(234,177,91),color(91,50,31));
    text(g,L"Album Roulette",RectF(r.X+4,r.Y+69,r.Width-8,28),16,hot?pale:gold,StringAlignmentCenter,false,true);
}
// Glow is confined to the glass of each illustrated valve. No full-frame
// brightness changes, abrupt flashes or synthesized pulses.
void tube_glow(Graphics&g,int ch){
    unsigned alpha=motion?temple_tube_glow(levels.rms[ch]):0;
    if(!alpha)return;
    const TempleSkin *skin=temple_skin(active_skin);
    float x=skin->valve_x[ch],y=skin->valve_y;
    GraphicsPath shape;shape.AddEllipse(RectF(x-skin->rx,y-skin->ry,2*skin->rx,2*skin->ry));
    PathGradientBrush glow(&shape);
    glow.SetCenterPoint(PointF(x,y));
    glow.SetCenterColor(rgb_color((BYTE)alpha,skin->tube));
    Color edge=rgb_color(0,skin->tube);INT n=1;glow.SetSurroundColors(&edge,&n);
    g.FillPath(&glow,&shape);
}
void driver(Graphics&g,float x,float y,float r,float bass,float amplitude,bool woofer){
    // Gasket and chassis are stationary. Only the inner diaphragm changes
    // radius and highlights: a direct response to that channel's bass.
    float travel=motion?temple_driver_motion(bass,woofer):0;
    float excursion=travel/(woofer?11.f:4.f);
    ellipse(g,x,y,r+6,color(216,166,86),color(51,30,18));
    ellipse(g,x,y,r+2,color(31,23,22),color(75,54,38));
    ellipse(g,x,y,r-2,color(12,9,13),color(43,29,39));
    ring(g,x,y,r-3,color(95,65,41),1.2f);
    float inner=r*.79f+travel;
    ellipse(g,x,y,inner,color(55,39,65),color(9,8,15));
    ring(g,x,y,inner-2,tinted((BYTE)(70+55*excursion),189,101,236),2);
    ellipse(g,x,y,inner*.78f,color(20,14,28),color(99,60,125));
    ellipse(g,x,y,inner*.40f,color(146,101,153),color(22,12,35));
    ring(g,x,y,inner*.40f,color(42,27,47),1);
    // Specular highlight follows the bass envelope rather than synthetic motion.
    float gloss=(motion?excursion:0);
    SolidBrush glint(tinted((BYTE)(80+40*gloss),237,187,255));
    g.FillEllipse(&glint,x-inner*.23f,y-inner*.32f,inner*.24f,inner*.12f);
    if(woofer){
        for(int i=0;i<6;i++)radial_line(g,x,y,r+1,r+5,i*pi/3,color(73,45,24),1.3f);
        if(motion)ring(g,x,y,r+8+3*excursion,tinted((BYTE)(amplitude*65),190,112,247),2);
    }
}
void speaker(Graphics&g,int ch){
    TempleHit id=ch?TEMPLE_RIGHT:TEMPLE_LEFT;
    RectF r=bounds(temple_rect(id));float x=r.X+r.Width/2;
    bool lit=focus_channel==ch||hovered==id;
    panel(g,r,15,color(56,43,35),color(18,14,20),lit?gold:color(137,91,47),lit?2.8f:1.6f);
    RectF inner(r.X+8,r.Y+8,r.Width-16,r.Height-16);
    panel(g,inner,13,color(27,22,25),color(9,8,13),color(89,60,39));
    for(float a:{r.X+15,r.GetRight()-15})for(float b:{r.Y+15,r.GetBottom()-15})screw(g,a,b);
    driver(g,x,r.Y+80,43,levels.rms[ch]*.4f,levels.rms[ch],false);
    driver(g,x,r.Y+208,75,levels.bass[ch],levels.rms[ch],true);
    text(g,ch?L"RIGHT":L"LEFT",RectF(r.X,r.Y+9,r.Width,19),13,lit?gold:muted,StringAlignmentCenter,false,true);
    text(g,focus_channel==ch?L"CHANNEL FOCUS":L"SOURCE",RectF(r.X,r.GetBottom()-23,r.Width,17),11,lit?pale:muted,StringAlignmentCenter);
}
void meter(Graphics&g,int ch,RectF r){
    bool lit=focus_channel==ch;
    panel(g,r,15,color(62,43,28),color(18,12,13),lit?gold:color(172,112,56),lit?2.7f:1.7f);
    RectF face(r.X+9,r.Y+9,r.Width-18,r.Height-18);
    // Tinted dial face, with a darker lower edge and an inset glass rim.
    panel(g,face,11,color(244,213,146),color(154,91,37),color(98,58,25),1.6f);
    float x=r.X+r.Width/2,y=r.Y+r.Height-27;
    constexpr float first=pi*1.12f,last=pi*1.88f,rad=84;
    auto angle=[&](float t){return first+(last-first)*t;};
    Pen arc(color(78,43,23),1.2f);
    g.DrawArc(&arc,x-rad,y-rad,2*rad,2*rad,first*180/pi,(last-first)*180/pi);
    for(int i=0;i<=20;i++){
        float a=angle(i/20.f);bool major=i%5==0;
        radial_line(g,x,y,rad-(major?10:5),rad,a,i>=18?Color(255,155,35,22):color(70,40,22),major?1.8f:1);
        if(major){
            wchar_t n[12];swprintf(n,12,L"%d",-40+2*i);
            auto pt=polar(x,y,rad+12,a);
            text(g,n,RectF(pt.X-18,pt.Y-8,36,16),10,color(70,38,19),StringAlignmentCenter);
        }
    }
    const float a=angle(temple_needle(levels.rms[ch]));auto tip=polar(x,y,rad-4,a);
    line(g,tinted(95,49,22,13),4,x+2,y+2,tip.X+2,tip.Y+2);
    line(g,color(78,29,19),2.6f,x,y,tip.X,tip.Y);
    ellipse(g,x,y,7,color(94,59,25),color(26,18,17));
    text(g,ch?L"R  ·  RMS dBFS":L"L  ·  RMS dBFS",RectF(r.X+19,r.Y+r.Height-25,r.Width-38,17),12,color(64,35,20),StringAlignmentCenter,false,true);
    // Source peaks are separate from the smoothed RMS needle.
    float peak=temple_peak_light(levels.peak[ch]);
    float near_full=temple_clamp((levels.peak[ch]-.94f)/.06f,0,1);
    float px=r.GetRight()-21,py=r.Y+22;
    if(peak>0)ring(g,px,py,6,Color((BYTE)(50*peak),255,170,54),2);
    ellipse(g,px,py,4.5f,Color(255,(BYTE)(85+170*peak),(BYTE)(49+139*peak-100*near_full),
                           (BYTE)(27+40*peak)),Color(255,(BYTE)(47+94*peak),(BYTE)(27+64*peak-24*near_full),20));
}
void transport(Graphics&g,TempleHit id,bool active){
    RectF r=bounds(temple_rect(id));float cx=r.X+r.Width/2,cy=r.Y+r.Height/2;
    float rad=id==TEMPLE_PLAY?35:25;
    bool hot=hovered==id;
    ellipse(g,cx,cy,rad+2,hot?color(255,228,162):color(189,130,61),color(67,36,19));
    ellipse(g,cx,cy,rad,color(62,43,38),color(13,11,16));
    ring(g,cx,cy,rad-3,hot?gold:color(103,64,35),1);
    SolidBrush ink(hot?pale:gold);
    if(id==TEMPLE_PLAY&&active){
        g.FillRectangle(&ink,cx-10,cy-13,6.f,26.f);g.FillRectangle(&ink,cx+4,cy-13,6.f,26.f);
    }else if(id==TEMPLE_PLAY){
        PointF p[]={PointF(cx-9,cy-14),PointF(cx+14,cy),PointF(cx-9,cy+14)};
        g.FillPolygon(&ink,p,3);
    }else{
        float d=id==TEMPLE_PREV?-1.f:1.f;
        PointF p[]={PointF(cx-d*8,cy-10),PointF(cx+d*8,cy),PointF(cx-d*8,cy+10)};
        g.FillPolygon(&ink,p,3);g.FillRectangle(&ink,cx+d*9-1.6f,cy-10,3.2f,20.f);
    }
}
void volume(Graphics&g){
    RectF r=bounds(temple_rect(TEMPLE_VOLUME));float x=r.X+r.Width/2,y=r.Y+34;
    float a=pi*.75f+pi*1.5f*player.volume/100.f;
    for(int i=0;i<=10;i++)radial_line(g,x,y,30,34,pi*.75f+pi*1.5f*i/10,color(141,94,49),1);
    ellipse(g,x,y,28,color(227,177,99),color(55,29,18));
    ellipse(g,x,y,24,color(98,71,49),color(22,17,21));
    ring(g,x,y,21,hovered==TEMPLE_VOLUME?gold:color(130,92,55),1.5f);
    radial_line(g,x,y,13,22,a,pale,3);
    wchar_t label[32];swprintf(label,32,L"Volume %u%%",player.volume);
    text(g,label,RectF(r.X-5,r.GetBottom()-18,r.Width+10,18),13,pale,StringAlignmentCenter);
}
void timer_label(wchar_t *out,unsigned seconds){swprintf(out,32,L"%u:%02u",seconds/60,seconds%60);}
void player_strip(Graphics&g){
    panel(g,RectF(36,588,1208,108),17,color(40,25,31),color(12,11,15),color(186,122,57),1.9f);
    text(g,player.title,RectF(57,608,252,31),20,pale,StringAlignmentNear,false,true);
    text(g,player.artist[0]?player.artist:L"Local player",RectF(57,645,252,24),14,muted);
    transport(g,TEMPLE_PREV,false);transport(g,TEMPLE_PLAY,player.playing!=FALSE);transport(g,TEMPLE_NEXT,false);
    RectF q=bounds(temple_rect(TEMPLE_SEEK));
    // Two actual traces from the short stereo sample window, not a fake waveform.
    for(int ch=0;ch<2;ch++){
        float cy=ch?644:621;PointF p[129];
        for(int i=0;i<129;i++){
            int at=std::min(TEMPLE_SAMPLES-1,i*8);
            float v=motion?((int)pcm[2*at+ch]-128)/128.f:0;
            p[i]=PointF(q.X+i*q.Width/128,cy-v*8.5f);
        }
        Pen wave(ch?gold:purple,1.3f);g.DrawLines(&wave,p,129);
    }
    line(g,color(85,62,70),4,q.X,q.Y+10,q.GetRight(),q.Y+10);
    if(player.seekable){
        float x=q.X+q.Width*player.fraction/10000.f;
        line(g,gold,4,q.X,q.Y+10,x,q.Y+10);ellipse(g,x,q.Y+10,5,pale,gold);
    }
    wchar_t a[32],b[32],label[80];timer_label(a,player.elapsed_seconds);timer_label(b,player.duration_seconds);
    swprintf(label,80,L"%ls / %ls",a,b);
    text(g,label,RectF(961,632,124,27),13,pale,StringAlignmentCenter);
    volume(g);
}
bool load_backdrop(unsigned skin,std::unique_ptr<Bitmap>&out){
    auto decoded=std::make_unique<Bitmap>(TEMPLE_W,TEMPLE_H,PixelFormat32bppPARGB);
    if(decoded->GetLastStatus()!=Ok)return false;
    HMODULE module=GetModuleHandleW(nullptr);
    HRSRC res=FindResourceW(module,MAKEINTRESOURCEW(temple_skin(skin)->resource),MAKEINTRESOURCEW(10));
    if(!res)return false;
    HGLOBAL loaded=LoadResource(module,res);
    DWORD size=SizeofResource(module,res);
    auto data=static_cast<const BYTE*>(LockResource(loaded));
    if(!data||!size||size>4*1024*1024)return false;
    IStream*stream=SHCreateMemStream(data,size);if(!stream)return false;
    bool ok=false;
    {
        Bitmap source(stream,FALSE);
        if(source.GetLastStatus()==Ok&&source.GetWidth()&&source.GetHeight()){
            Graphics g(decoded.get());g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.Clear(Color(255,15,12,16));ok=g.DrawImage(&source,Rect(0,0,TEMPLE_W,TEMPLE_H))==Ok;
        }
    }
    stream->Release();
    if(ok)out=std::move(decoded);
    return ok;
}
bool create_art(unsigned skin){
    GdiplusStartupInput input;
    if(GdiplusStartup(&gdip,&input,nullptr)!=Ok){gdip=0;return false;}
    canvas=std::make_unique<Bitmap>(TEMPLE_W,TEMPLE_H,PixelFormat32bppPARGB);
    return canvas->GetLastStatus()==Ok&&load_backdrop(skin,backdrop);
}
void release_art(){
    present.reset();present.failed_w=present.failed_h=0;
    canvas.reset();backdrop.reset();
    if(gdip){GdiplusShutdown(gdip);gdip=0;}
}
void render(bool side_roulette){
    Graphics g(canvas.get());
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    g.DrawImage(backdrop.get(),0,0,TEMPLE_W,TEMPLE_H);
    // A restrained header and separate physical instruments preserve the art.
    text(g,L"MANTRA",RectF(38,18,330,49),45,gold,StringAlignmentNear,true,true);
    text(g,temple_skin(active_skin)->subtitle,RectF(41,67,310,18),13,pale);
    small_button(g,TEMPLE_SKIN_NEXT,L"Next skin");
    if(!side_roulette)small_button(g,TEMPLE_ROULETTE,L"Album Roulette");
    small_button(g,TEMPLE_MOTION,motion?L"Motion on":L"Motion off");
    small_button(g,TEMPLE_FULL,fullscreen?L"Windowed":L"Fullscreen");
    small_button(g,TEMPLE_CLOSE,L"Library");
    tube_glow(g,0);tube_glow(g,1);
    speaker(g,0);speaker(g,1);
    meter(g,0,RectF(308,450,304,137));meter(g,1,RectF(668,450,304,137));
    // These are pre-EQ/pre-volume source readings; never claim output calibration.
    text(g,L"SOURCE",RectF(613,530,54,20),10,muted,StringAlignmentCenter);
    player_strip(g);
}
TempleViewport viewport(HWND h){RECT r{};GetClientRect(h,&r);return temple_viewport((unsigned)r.right,(unsigned)r.bottom);}
void paint(HWND h){
    PAINTSTRUCT ps;HDC dc=BeginPaint(h,&ps);
    RECT client{};GetClientRect(h,&client);
    unsigned w=(unsigned)client.right,ht=(unsigned)client.bottom;
    if(canvas&&backdrop&&present.ensure(dc,w,ht)){
        auto v=temple_viewport(w,ht);
        bool side=temple_roulette_side(v);
        render(side);
        {
            Graphics g(present.dc);
            g.Clear(Color(255,8,6,10));g.SetInterpolationMode(InterpolationModeHighQualityBilinear);
            if(v.scale>0)g.DrawImage(canvas.get(),RectF(v.x,v.y,TEMPLE_W*v.scale,TEMPLE_H*v.scale));
            if(side){
                g.SetSmoothingMode(SmoothingModeAntiAlias);
                g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
                Matrix m(v.scale,0,0,v.scale,v.x,v.y);g.SetTransform(&m);
                roulette_card(g,v);g.ResetTransform();
            }
            g.Flush(FlushIntentionSync);
        }
        // Paint the completed opaque frame in one blit. No screen clear,
        // per-layer draw calls or visible intermediate frames.
        BitBlt(dc,0,0,(int)w,(int)ht,present.dc,0,0,SRCCOPY);
    }else if(w&&ht){
        // No visible clear even on allocation failure. Fall back to the
        // original library via a queued message outside this paint.
        PostMessageW(h,WM_APP+1,0,0);
    }
    EndPaint(h,&ps);
}
bool visible_view(HWND h){return temple_owner&&!IsIconic(temple_owner)&&IsWindowVisible(h);}
void update_capture(HWND h){temple_capture(motion&&visible_view(h));}
void refresh(HWND h){
    if(!visible_view(h)){temple_capture(FALSE);return;}
    ULONGLONG now=GetTickCount64();float dt=updated?std::min(.25f,float(now-updated)/1000.f):.033f;updated=now;
    TemplePlayback next{};temple_playback(&next);
    bool changed=memcmp(&next,&player,sizeof(player))!=0;player=next;
    bool fresh=false;
    if(motion&&player.playing&&temple_snapshot(pcm,&seen,&rate)){
        target=temple_analyse(pcm,rate);last_samples=now;fresh=true;
    }
    if(!motion||!player.playing||!last_samples||now-last_samples>270){
        target={};memset(pcm,128,sizeof(pcm));
    }
    auto before=levels;
    if(motion)temple_smooth(&levels,&target,dt);else levels={};
    if(changed||fresh||memcmp(&before,&levels,sizeof(levels)))InvalidateRect(h,nullptr,FALSE);
}
void toggle_full(HWND h){
    if(!temple_owner)return;
    HWND host=temple_owner;
    if(!fullscreen){
        previous={sizeof(previous)};GetWindowPlacement(host,&previous);
        previous_style=GetWindowLongPtrW(host,GWL_STYLE);
        MONITORINFO m{sizeof(m)};
        if(!GetMonitorInfoW(MonitorFromWindow(host,MONITOR_DEFAULTTONEAREST),&m))return;
        fullscreen=true;
        SetWindowLongPtrW(host,GWL_STYLE,(previous_style&~(WS_OVERLAPPEDWINDOW|WS_MAXIMIZE|WS_MINIMIZE))|WS_POPUP|WS_CLIPCHILDREN);
        SetWindowPos(host,HWND_TOP,m.rcMonitor.left,m.rcMonitor.top,m.rcMonitor.right-m.rcMonitor.left,
                     m.rcMonitor.bottom-m.rcMonitor.top,SWP_FRAMECHANGED);
    }else{
        fullscreen=false;
        SetWindowLongPtrW(host,GWL_STYLE,previous_style);
        SetWindowPlacement(host,&previous);
        SetWindowPos(host,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
    }
    temple_resize(host);InvalidateRect(h,nullptr,FALSE);
}
void set_motion(HWND h,bool enabled){
    motion=enabled;
    DWORD value=motion;
    RegSetKeyValueW(HKEY_CURRENT_USER,L"Software\\MANTRA\\Appearance",L"GoldenTempleMotion",REG_DWORD,&value,sizeof(value));
    if(!motion){target={};levels={};memset(pcm,128,sizeof(pcm));last_samples=0;}
    update_capture(h);
}
void command(HWND h,TempleHit hit,float x,float y){
    switch(hit){
    case TEMPLE_LEFT:focus_channel=focus_channel==0?-1:0;break;
    case TEMPLE_RIGHT:focus_channel=focus_channel==1?-1:1;break;
    case TEMPLE_PREV:temple_command(TEMPLE_COMMAND_PREV,0);break;
    case TEMPLE_PLAY:temple_command(TEMPLE_COMMAND_PLAY,0);break;
    case TEMPLE_NEXT:temple_command(TEMPLE_COMMAND_NEXT,0);break;
    case TEMPLE_SEEK:if(player.seekable)temple_command(TEMPLE_COMMAND_SEEK,temple_seek(x));break;
    case TEMPLE_VOLUME:
        volume_drag=true;drag_y=y;drag_volume=player.volume;SetCapture(h);break;
    case TEMPLE_MOTION:set_motion(h,!motion);break;
    case TEMPLE_FULL:toggle_full(h);break;
    case TEMPLE_CLOSE:temple_command(TEMPLE_COMMAND_LIBRARY,0);return;
    case TEMPLE_ROULETTE:temple_command(TEMPLE_COMMAND_ROULETTE,0);break;
    case TEMPLE_SKIN_NEXT:temple_command(TEMPLE_COMMAND_NEXT_SKIN,0);break;
    default:break;
    }
    refresh(h);InvalidateRect(h,nullptr,FALSE);
}
void volume_step(int delta){
    unsigned v=(unsigned)std::clamp((int)player.volume+delta,0,100);
    temple_command(TEMPLE_COMMAND_VOLUME,v);
}
LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    switch(msg){
    case WM_CREATE:
        if(!SetTimer(h,1,33,nullptr))return -1;return 0;
    case WM_TIMER:if(wp==1)refresh(h);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:paint(h);return 0;
    case WM_SIZE:InvalidateRect(h,nullptr,FALSE);return 0;
    case WM_GETDLGCODE:return DLGC_WANTALLKEYS;
    case WM_MOUSEMOVE:{
        float x=0,y=0;TempleHit hot=temple_hit_view(viewport(h),(float)GET_X_LPARAM(lp),(float)GET_Y_LPARAM(lp),&x,&y);
        if(volume_drag){
            auto v=viewport(h);if(v.scale>0)y=(GET_Y_LPARAM(lp)-v.y)/v.scale;
            temple_command(TEMPLE_COMMAND_VOLUME,temple_volume_drag(drag_volume,y-drag_y));refresh(h);
        }
        if(hot!=hovered){hovered=hot;InvalidateRect(h,nullptr,FALSE);}
        TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,h,0};TrackMouseEvent(&t);
        SetCursor(LoadCursorW(nullptr,MAKEINTRESOURCEW(hot==TEMPLE_NONE?32512:32649)));return 0;
    }
    case WM_MOUSELEAVE:hovered=TEMPLE_NONE;InvalidateRect(h,nullptr,FALSE);return 0;
    case WM_LBUTTONDOWN:{
        float x=0,y=0;TempleHit hit=temple_hit_view(viewport(h),(float)GET_X_LPARAM(lp),(float)GET_Y_LPARAM(lp),&x,&y);
        SetFocus(h);command(h,hit,x,y);return 0;
    }
    case WM_LBUTTONUP:if(volume_drag)ReleaseCapture();volume_drag=false;return 0;
    case WM_CAPTURECHANGED:volume_drag=false;return 0;
    case WM_MOUSEWHEEL:{
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ScreenToClient(h,&p);float x=0,y=0;
        if(temple_hit_view(viewport(h),(float)p.x,(float)p.y,&x,&y)==TEMPLE_VOLUME){
            volume_step(GET_WHEEL_DELTA_WPARAM(wp)>0?3:-3);refresh(h);
        }return 0;
    }
    case WM_KEYDOWN:
        switch(wp){
        case VK_SPACE:command(h,TEMPLE_PLAY,0,0);return 0;
        case VK_LEFT:command(h,TEMPLE_PREV,0,0);return 0;
        case VK_RIGHT:command(h,TEMPLE_NEXT,0,0);return 0;
        case VK_UP:volume_step(5);refresh(h);return 0;
        case VK_DOWN:volume_step(-5);refresh(h);return 0;
        case 'L':command(h,TEMPLE_LEFT,0,0);return 0;
        case 'R':command(h,TEMPLE_RIGHT,0,0);return 0;
        case 'M':command(h,TEMPLE_MOTION,0,0);return 0;
        case 'D':command(h,TEMPLE_ROULETTE,0,0);return 0;
        case 'S':command(h,TEMPLE_SKIN_NEXT,0,0);return 0;
        case VK_F11:toggle_full(h);return 0;
        case VK_ESCAPE:if(fullscreen)toggle_full(h);else temple_command(TEMPLE_COMMAND_LIBRARY,0);return 0;
        }break;
    case WM_APP+1:{
        HWND host=temple_owner;
        temple_command(TEMPLE_COMMAND_LIBRARY,0);
        MessageBoxW(host,L"UI Beaking could not allocate its display buffer. Try a smaller window.",L"MANTRA",MB_OK|MB_ICONWARNING);
        return 0;
    }
    case WM_CLOSE:temple_command(TEMPLE_COMMAND_LIBRARY,0);return 0;
    case WM_DESTROY:
        KillTimer(h,1);temple_capture(FALSE);temple_window=nullptr;temple_owner=nullptr;fullscreen=false;volume_drag=false;
        release_art();return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}
}
extern "C" BOOL temple_input_target(HWND target){return temple_window&&target==temple_window;}
extern "C" void temple_resize(HWND owner){
    if(!temple_window||temple_owner!=owner)return;
    if(IsIconic(owner)){temple_capture(FALSE);return;}
    RECT r{};GetClientRect(owner,&r);
    int top=(int)temple_menu_height(fullscreen);
    SetWindowPos(temple_window,HWND_TOP,0,top,r.right,std::max(0,(int)r.bottom-top),
                 SWP_NOACTIVATE|SWP_SHOWWINDOW);
    update_capture(temple_window);
}
extern "C" BOOL temple_open(HWND owner,unsigned selected){
    if(!temple_skin_valid(selected))selected=TEMPLE_SKIN_GOLD;
    wchar_t caption[80];swprintf(caption,80,L"MANTRA · %ls",temple_skin(selected)->name);
    if(temple_window){
        if(selected!=active_skin){
            bool ok=false;
            try{ok=load_backdrop(selected,backdrop);}catch(...){}
            if(!ok){
                MessageBoxW(owner,L"Could not load the bundled skin. Your current skin is unchanged.",L"MANTRA",MB_OK|MB_ICONWARNING);
                return FALSE;
            }
            update_palette(selected);SetWindowTextW(temple_window,caption);
            InvalidateRect(temple_window,nullptr,FALSE);
        }
        temple_resize(owner);SetFocus(temple_window);return TRUE;
    }
    try{
        if(!create_art(selected)){
            release_art();MessageBoxW(owner,L"Could not load the bundled skin.",L"MANTRA",MB_OK|MB_ICONWARNING);return FALSE;
        }
        update_palette(selected);
        memset(pcm,128,sizeof(pcm));levels={};target={};seen=rate=0;updated=last_samples=0;hovered=TEMPLE_NONE;focus_channel=-1;
        DWORD value=1,size=sizeof(value);
        if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\MANTRA\\Appearance",L"GoldenTempleMotion",RRF_RT_REG_DWORD,nullptr,&value,&size)!=ERROR_SUCCESS)value=1;
        motion=value!=0;
        temple_playback(&player);
        HINSTANCE instance=GetModuleHandleW(nullptr);
        WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=instance;cls.lpszClassName=L"MantraGoldenTemple";
        cls.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512)); // no background brush
        RegisterClassW(&cls);
        temple_owner=owner;
        // A real child view in MANTRA's original top-level window. The
        // original controls remain in place and keep their data/state.
        temple_window=CreateWindowW(cls.lpszClassName,caption,WS_CHILD|WS_CLIPSIBLINGS,
            0,0,1,1,owner,nullptr,instance,nullptr);
        if(!temple_window){temple_owner=nullptr;temple_capture(FALSE);release_art();return FALSE;}
        temple_resize(owner);SetFocus(temple_window);UpdateWindow(temple_window);return TRUE;
    }catch(...){if(temple_window)DestroyWindow(temple_window);else{temple_owner=nullptr;temple_capture(FALSE);release_art();}return FALSE;}
}
extern "C" void temple_close(){
    if(!temple_window)return;
    HWND host=temple_owner;
    if(fullscreen)toggle_full(temple_window);
    DestroyWindow(temple_window);
    if(host&&IsWindow(host)){
        RedrawWindow(host,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
}
