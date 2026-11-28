/* SPDX-License-Identifier: GPL-3.0-or-later */
static void paint_timeline(HWND bar,HDC dc){
    RECT bounds,channel;
    GetClientRect(bar,&bounds);
    SendMessageW(bar,TBM_GETCHANNELRECT,0,(LPARAM)&channel);
    FillRect(dc,&bounds,dark);
    int y=(bounds.bottom-bounds.top)/2-2;
    int pos=(int)SendMessageW(bar,TBM_GETPOS,0,0);
    int x=channel.left+MulDiv(channel.right-channel.left,pos,10000);
    HBRUSH brush=(HBRUSH)GetStockObject(DC_BRUSH);
    RECT rail={channel.left,y-1,channel.right,y+2};
    SetDCBrushColor(dc,RGB(103,89,79));FillRect(dc,&rail,brush);
    int cache=cache_percent();
    if(cache>=0){RECT buffer={channel.left,y-5,channel.left+MulDiv(channel.right-channel.left,cache,100),y-3};
        SetDCBrushColor(dc,RGB(110,160,153));FillRect(dc,&buffer,brush);}
    rail.right=x;
    SetDCBrushColor(dc,skin_color(skin.button,150,218,RGB(202,139,96)));FillRect(dc,&rail,brush);
    for(int i=0;i<=4;i++){
        int mark=channel.left+MulDiv(channel.right-channel.left,i,4);
        RECT tick={mark,y+5,mark+1,y+10};
        SetDCBrushColor(dc,RGB(224,196,163));FillRect(dc,&tick,brush);
    }
    RECT handle={x-3,y-6,x+4,y+7};
    SetDCBrushColor(dc,IsWindowEnabled(bar)?RGB(247,216,174):RGB(135,120,103));
    FillRect(dc,&handle,brush);
    if(GetFocus()==bar)DrawFocusRect(dc,&bounds);
}
