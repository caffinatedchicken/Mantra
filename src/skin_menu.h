// SPDX-License-Identifier: GPL-3.0-or-later
#include "skin_format.h"
static const wchar_t skin_key[]=L"Software\\MANTRA\\Appearance";
#include "theme_controls.h"
static unsigned skin_flags;
static HMENU skin_menu,temple_skin_menu;
static const unsigned temple_skin_commands[TEMPLE_SKIN_COUNT]={GOLDEN_TEMPLE,TEMPLE_GROVE,TEMPLE_CRYPT,TEMPLE_ASTRAL};
static unsigned cover_generation;
static HANDLE skin_worker;
static wchar_t pending_cover[32768];
static const SkinPalette original_skin={360,360,360};
static void persist_skin(void){
    RegSetKeyValueW(HKEY_CURRENT_USER,skin_key,L"Face",REG_DWORD,&face_id,sizeof(face_id));
    RegSetKeyValueW(HKEY_CURRENT_USER,skin_key,L"Current",REG_BINARY,&skin,sizeof(skin));
    RegSetKeyValueW(HKEY_CURRENT_USER,skin_key,L"Options",REG_DWORD,&skin_flags,sizeof(skin_flags));
}
static void random_skin(void){
    unsigned random;
    if(!RtlGenRandom(&random,sizeof(random)))random=GetTickCount();
    unsigned hue=random%360;
    SkinPalette candidate=skin;
    skin_roll(&candidate,skin_flags,hue);
    if(!memcmp(&candidate,&skin,sizeof(skin)))skin_roll(&candidate,skin_flags,(hue+47)%360);
    skin=candidate;
}
static int load_palette(const wchar_t *name,SkinPalette *p){
    SkinPalette value;DWORD bytes=sizeof(value);
    if(RegGetValueW(HKEY_CURRENT_USER,skin_key,name,RRF_RT_REG_BINARY,NULL,&value,&bytes) ||
       bytes!=sizeof(value) || !skin_valid(value))return 0;
    *p=value;return 1;
}
static void skin_init(void){
    DWORD size=sizeof(ambient_mode);
    if(RegGetValueW(HKEY_CURRENT_USER,skin_key,L"AmbientSpectrum",RRF_RT_REG_DWORD,NULL,&ambient_mode,&size) || ambient_mode>3)
        ambient_mode=1;
    load_text_style();
    DWORD bytes=sizeof(skin_flags);
    RegGetValueW(HKEY_CURRENT_USER,skin_key,L"Face",RRF_RT_REG_DWORD,NULL,&face_id,&bytes);
    if(face_id>=4)face_id=0;
    bytes=sizeof(skin_flags);
    if(!load_palette(L"Current",&skin))skin=faces[face_id].palette;
    RegGetValueW(HKEY_CURRENT_USER,skin_key,L"Options",RRF_RT_REG_DWORD,NULL,&skin_flags,&bytes);
    if(skin_flags&ROLL_START){random_skin();persist_skin();}
}
static void attach_skin_menu(HMENU bar){
    skin_menu=CreatePopupMenu();
    HMENU builtins=CreatePopupMenu();
    for(unsigned i=0;i<4;i++)AppendMenuW(builtins,MF_STRING,SKIN_ANALOG+i,faces[i].name);
    AppendMenuW(skin_menu,MF_POPUP,(UINT_PTR)builtins,L"Built-in skins");
    temple_skin_menu=CreatePopupMenu();
    for(unsigned i=0;i<TEMPLE_SKIN_COUNT;i++)
        AppendMenuW(temple_skin_menu,MF_STRING,temple_skin_commands[i],temple_skin(i)->name);
    AppendMenuW(temple_skin_menu,MF_STRING|MF_CHECKED,GOLDEN_TEMPLE_CLASSIC,L"Classic library");
    CheckMenuRadioItem(temple_skin_menu,GOLDEN_TEMPLE,TEMPLE_ASTRAL,GOLDEN_TEMPLE_CLASSIC,MF_BYCOMMAND);
    AppendMenuW(skin_menu,MF_POPUP,(UINT_PTR)temple_skin_menu,L"UI Beaking");
    ambient_menu=CreatePopupMenu();
    const wchar_t *strengths[]={L"Off",L"Subtle",L"Normal",L"Vivid"};
    for(int i=0;i<4;i++)AppendMenuW(ambient_menu,MF_STRING,AMBIENT_OFF+i,strengths[i]);
    CheckMenuRadioItem(ambient_menu,AMBIENT_OFF,AMBIENT_VIVID,AMBIENT_OFF+ambient_mode,MF_BYCOMMAND);
    AppendMenuW(skin_menu,MF_POPUP,(UINT_PTR)ambient_menu,L"Ambient Spectrum");
    AppendMenuW(skin_menu,MF_STRING,SKIN_ROLL,L"Reroll skin");
    const wchar_t *labels[]={L"Lock background",L"Lock display",L"Lock transport buttons",L"Randomize on startup",L"Randomize on album change",L"Use album cover colors"};
    for(int i=0;i<6;i++)AppendMenuW(skin_menu,MF_STRING|((skin_flags&(1u<<i))?MF_CHECKED:0),SKIN_LOCK+i,labels[i]);
    AppendMenuW(skin_menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(skin_menu,MF_STRING,SKIN_SAVE,L"Save current skin");
    AppendMenuW(skin_menu,MF_STRING,SKIN_RESTORE,L"Load saved skin");
    AppendMenuW(skin_menu,MF_STRING,SKIN_EXPORT,L"Export skin…");
    AppendMenuW(skin_menu,MF_STRING,SKIN_IMPORT,L"Import skin…");
    AppendMenuW(skin_menu,MF_STRING,SKIN_TEXT,L"Text font, color and effects…");
    AppendMenuW(skin_menu,MF_STRING,SKIN_TEXT_RESET,L"Use skin text defaults");
    AppendMenuW(skin_menu,MF_STRING,SKIN_DEFAULT,L"Restore original colors");
    AppendMenuW(bar,MF_POPUP,(UINT_PTR)skin_menu,L"Skin Roulette");
}
static void apply_skin(void){
    HBRUSH background=CreateSolidBrush(SKIN_BG),surface=CreateSolidBrush(SKIN_PANEL);
    if(!background || !surface){DeleteObject(background);DeleteObject(surface);return;}
    DeleteObject(dark);DeleteObject(panel);dark=background;panel=surface;
    TreeView_SetBkColor(albums,SKIN_PANEL);
    TreeView_SetTextColor(albums,SKIN_INK);
    EnumThreadWindows(GetCurrentThreadId(),refresh_theme,0);lyrics_theme();
    persist_skin();
}
static int skin_file(int writing){
    wchar_t path[MAX_PATH]=L"";
    OPENFILENAMEW dialog={sizeof(dialog)};dialog.hwndOwner=win;dialog.lpstrFile=path;dialog.nMaxFile=MAX_PATH;
    dialog.lpstrFilter=L"MANTRA skin\0*.mantraskin\0\0";dialog.lpstrDefExt=L"mantraskin";
    dialog.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(writing?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!shield_file_picker(&dialog,writing,FALSE))return 0;
    GUID adapter;HANDLE lease=NULL;
    LONG mode=shield_request_mode(&adapter,&lease);
    FILE *file=NULL;
    if(mode==ERROR_SUCCESS && (lease || shield_plain_local(path)))
        file=_wfopen(path,writing?L"wb":L"rb");
    int ok=0;
    if(file){
        if(writing)ok=fprintf(file,"MANTRA-SKIN-2 %u %u %u %u\n",face_id,skin.bg,skin.display,skin.button)>0;
        else{
            char buf[96];SavedFace next={face_id,skin};
            size_t n=fread(buf,1,sizeof(buf)-1,file);buf[n]=0;
            if(feof(file) && !memchr(buf,0,n) &&
               read_face(buf,&next)){
                skin=next.colors;face_id=next.face;ok=1;
            }
        }
        if(fclose(file))ok=0;
    }
    if(lease)CloseHandle(lease);
    if(!ok)MessageBoxW(win,L"Could not read or write this MANTRA skin.",L"Skin Roulette",MB_ICONWARNING);
    return ok;
}
static void skin_command(int cmd){
    ++cover_generation;pending_cover[0]=0;
    if(cmd>=SKIN_LOCK && cmd<SKIN_LOCK+6){
        unsigned bit=1u<<(cmd-SKIN_LOCK);skin_flags^=bit;
        CheckMenuItem(skin_menu,cmd,MF_BYCOMMAND|((skin_flags&bit)?MF_CHECKED:MF_UNCHECKED));
        persist_skin();return;
    }
    switch(cmd){
    case SKIN_TEXT:case SKIN_TEXT_RESET:change_text_style(cmd==SKIN_TEXT_RESET);return;
    case SKIN_ROLL:random_skin();break;
    case SKIN_SAVE:{
        SavedFace fav={face_id,skin};
        status(RegSetKeyValueW(HKEY_CURRENT_USER,skin_key,L"FavoriteFace",REG_BINARY,&fav,sizeof(fav))?
            L"Could not save skin.":L"Skin saved. Choose Load saved skin to recall it.");return;}
    case SKIN_RESTORE:{
        SavedFace fav;DWORD bytes=sizeof(fav);
        if(!RegGetValueW(HKEY_CURRENT_USER,skin_key,L"FavoriteFace",RRF_RT_REG_BINARY,NULL,&fav,&bytes) &&
           bytes==sizeof(fav) && fav.face<4 && skin_valid(fav.colors)){face_id=fav.face;skin=fav.colors;break;}
        if(!load_palette(L"Favorite",&skin)){status(L"No saved skin yet.");return;}break;}
    case SKIN_EXPORT:skin_file(1);return;
    case SKIN_IMPORT:if(!skin_file(0))return;break;
    case SKIN_ANALOG:case SKIN_PHOSPHOR:case SKIN_OBSIDIAN:case SKIN_SILVER:
        face_id=cmd-SKIN_ANALOG;skin=faces[face_id].palette;break;
    case SKIN_DEFAULT:skin=original_skin;break;
    }
    apply_skin();
}
extern HBITMAP nav_track_cover(const wchar_t*);
typedef struct {uint64_t offset;unsigned size;} SkinPicture;
static void skin_picture(void *ctx,drflac_metadata *m){
    SkinPicture *p=ctx;
    if(m->type==DRFLAC_METADATA_BLOCK_TYPE_PICTURE && (!p->size || m->data.picture.type==3) &&
       m->data.picture.pictureDataSize<=16*1024*1024){
        p->offset=m->data.picture.pictureDataOffset;p->size=m->data.picture.pictureDataSize;
    }
}
typedef struct {HWND owner;unsigned generation;wchar_t track[32768];} SkinArtJob;
static DWORD WINAPI skin_art_worker(void *arg){
    SkinArtJob *job=arg;HBITMAP bitmap=NULL;int hue=-1;
    HANDLE lease=NULL;
    if(!wcsncmp(job->track,L"nav://",6))bitmap=nav_track_cover(job->track);
    else if(native_file_access(job->track,&lease)){
        SkinPicture pic={0};
        drflac *f=drflac_open_file_with_metadata_w(job->track,skin_picture,&pic,NULL);
        if(f)drflac_close(f);
        bitmap=load_cover(job->track,pic.offset,pic.size);
    }
    if(lease)CloseHandle(lease);
    if(bitmap){
        HDC dc=CreateCompatibleDC(NULL);HGDIOBJ old=SelectObject(dc,bitmap);
        int votes[24]={0};
        for(int y=8;y<256;y+=16)for(int x=8;x<256;x+=16){
            COLORREF c=GetPixel(dc,x,y);
            int r=GetRValue(c),g=GetGValue(c),b=GetBValue(c);
            int hi=max(r,max(g,b)),lo=min(r,min(g,b)),span=hi-lo;
            if(span<24 || hi<55)continue;
            int h=hi==r?60*(g-b)/span:hi==g?120+60*(b-r)/span:240+60*(r-g)/span;
            votes[((h+360)%360)/15]+=span;
        }
        int best=0;
        for(int i=0;i<24;i++)if(votes[i]>best){best=votes[i];hue=15*i+7;}
        SelectObject(dc,old);DeleteDC(dc);DeleteObject(bitmap);
    }
    PostMessageW(job->owner,WM_APP+27,job->generation,hue);free(job);return 0;
}
static int request_skin_art(const wchar_t *track){
    if(skin_worker){wcscpy(pending_cover,track);return 1;}
    SkinArtJob *job=calloc(1,sizeof(*job));if(!job)return 0;
    job->owner=win;job->generation=cover_generation;wcscpy(job->track,track);
    skin_worker=CreateThread(NULL,0,skin_art_worker,job,0,NULL);
    if(!skin_worker)free(job);
    return skin_worker!=NULL;
}
static void skin_cover_done(unsigned generation,int hue){
    if(skin_worker){CloseHandle(skin_worker);skin_worker=NULL;}
    if(generation==cover_generation){
        if(hue>=0)skin_roll(&skin,skin_flags,(unsigned)hue);else random_skin();
        apply_skin();
    }
    if(pending_cover[0]){request_skin_art(pending_cover);pending_cover[0]=0;}
}
extern int nav_skin_album(const wchar_t*,wchar_t*,size_t);
static void skin_playing(const wchar_t *track){
    static wchar_t previous[32768];
    wchar_t album[32768];
    if(!wcsncmp(track,L"nav://",6)){
        if(!nav_skin_album(track,album,32768))return;
    }else{
        const wchar_t *slash=wcsrchr(track,L'\\');
        if(!slash || slash-track>=32767)return;
        wmemcpy(album,track,slash-track);album[slash-track]=0;
    }
    if(!wcscmp(previous,album))return;
    int changed=previous[0]!=0;wcscpy(previous,album);
    ++cover_generation;pending_cover[0]=0;
    if(changed && (skin_flags&ROLL_ALBUM)){
        if((skin_flags&32) && request_skin_art(track))return;
        random_skin();apply_skin();
    }
}
