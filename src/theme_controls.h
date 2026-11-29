// SPDX-License-Identifier: GPL-3.0-or-later
COLORREF theme_ink(void){return SKIN_INK;}
COLORREF theme_surface(void){return SKIN_PANEL;}
COLORREF theme_background(void){return SKIN_BG;}
typedef struct {LOGFONTW font;COLORREF color;} TextStyle;
static TextStyle text_style;
int theme_type(LOGFONTW *type){
    if(!text_font)return 0;
    *type=text_style.font;return 1;
}
static BOOL CALLBACK theme_child(HWND child,LPARAM unused){
    HFONT old=(HFONT)GetPropW(child,L"MantraOriginalFont");
    if(text_font && !old){
        old=(HFONT)SendMessageW(child,WM_GETFONT,0,0);
        if(!old)old=(HFONT)GetStockObject(DEFAULT_GUI_FONT);
        SetPropW(child,L"MantraOriginalFont",old);
    }
    if(text_font || old)SendMessageW(child,WM_SETFONT,(WPARAM)(text_font?text_font:old),FALSE);
    if(!text_font && old)RemovePropW(child,L"MantraOriginalFont");
    return TRUE;
}
static LRESULT CALLBACK dialog_colors(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
    if(m==WM_NCDESTROY)RemovePropW(h,L"MantraThemedDialog");
    if(m==WM_CTLCOLORDLG)return (LRESULT)dark;
    if(m==WM_CTLCOLORSTATIC || m==WM_CTLCOLORLISTBOX || m==WM_CTLCOLOREDIT || m==WM_CTLCOLORBTN){
        BOOL field=m==WM_CTLCOLORLISTBOX || m==WM_CTLCOLOREDIT;
        SetBkColor((HDC)w,field?SKIN_PANEL:SKIN_BG);SetTextColor((HDC)w,SKIN_INK);
        return (LRESULT)(field?panel:dark);
    }
    return DefSubclassProc(h,m,w,l);
}
void theme_dialog(HWND h){
    if(SetWindowSubclass(h,dialog_colors,1,0))SetPropW(h,L"MantraThemedDialog",(HANDLE)1);
    EnumChildWindows(h,theme_child,0);
}
static BOOL CALLBACK refresh_theme(HWND h,LPARAM unused){
    if(h==win || h==floats[0] || h==floats[1] || GetPropW(h,L"MantraThemedDialog")){
        EnumChildWindows(h,theme_child,0);
        RedrawWindow(h,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
    return TRUE;
}
static void load_text_style(void){
    DWORD bytes=sizeof(text_style);
    if(!RegGetValueW(HKEY_CURRENT_USER,skin_key,L"TextStyle",RRF_RT_REG_BINARY,NULL,&text_style,&bytes) && bytes==sizeof(text_style)){
        text_style.font.lfFaceName[LF_FACESIZE-1]=0;
        text_font=CreateFontIndirectW(&text_style.font);text_color=text_style.color;
    }
}
static void change_text_style(BOOL reset){
    HFONT before=text_font;
    if(reset){
        text_font=NULL;RegDeleteKeyValueW(HKEY_CURRENT_USER,skin_key,L"TextStyle");
    }else{
        TextStyle next=text_style;
        if(!text_font){GetObjectW(font,sizeof(next.font),&next.font);next.color=SKIN_INK;}
        CHOOSEFONTW picker={sizeof(picker)};picker.hwndOwner=win;picker.lpLogFont=&next.font;
        picker.rgbColors=next.color;picker.Flags=CF_SCREENFONTS|CF_INITTOLOGFONTSTRUCT|CF_EFFECTS|CF_NOSIZESEL;
        if(!ChooseFontW(&picker))return;
        next.font.lfHeight=-16;next.font.lfWidth=0;
        HFONT chosen=CreateFontIndirectW(&next.font);if(!chosen)return;
        text_style=next;text_style.color=text_color=picker.rgbColors;text_font=chosen;
        RegSetKeyValueW(HKEY_CURRENT_USER,skin_key,L"TextStyle",REG_BINARY,&text_style,sizeof(text_style));
    }
    TreeView_SetTextColor(albums,SKIN_INK);
    EnumThreadWindows(GetCurrentThreadId(),refresh_theme,0);lyrics_theme();
    if(before)DeleteObject(before);
}
