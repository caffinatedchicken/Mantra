/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* Fixed-length portable format. Each signed dB value is biased by 12. */
static BOOL eq_file(HWND h,BOOL writing,EqSettings *curve,wchar_t name[128]){
    wchar_t path[MAX_PATH]=L"";
    OPENFILENAMEW dialog={sizeof(dialog)};
    dialog.hwndOwner=h;dialog.lpstrFile=path;dialog.nMaxFile=MAX_PATH;
    dialog.lpstrFilter=L"MANTRA equalizer preset\0*.mantraeq\0\0";dialog.lpstrDefExt=L"mantraeq";
    dialog.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(writing?OFN_OVERWRITEPROMPT:OFN_FILEMUSTEXIST);
    if(!shield_file_picker(&dialog,writing,FALSE))return FALSE;
    HANDLE lease=NULL;BOOL ok=FALSE;
    if(native_file_access(path,&lease)){
        FILE *file=_wfopen(path,writing?L"wb":L"rb");
        if(file){
            unsigned char data[8+1+EQ_BANDS]="MANTRAE1";
            if(writing){
                data[8]=(unsigned char)(curve->preamp+12);
                for(int i=0;i<EQ_BANDS;i++)data[9+i]=(unsigned char)(curve->band[i]+12);
                ok=fwrite(data,1,sizeof(data),file)==sizeof(data);
            }else if(fread(data,1,sizeof(data),file)==sizeof(data) &&
                     fgetc(file)==EOF && !ferror(file) && !memcmp(data,"MANTRAE1",8)){
                EqSettings next={0};next.preamp=(int)data[8]-12;
                for(int i=0;i<EQ_BANDS;i++)next.band[i]=(int)data[i+9]-12;
                if(eq_valid(&next)){next.enabled=curve->enabled;*curve=next;ok=TRUE;}
            }
            if(fclose(file))ok=FALSE;
        }
    }
    if(lease)CloseHandle(lease);
    if(!ok){MessageBoxW(h,L"Could not read or write this preset.",L"Equalizer",MB_ICONWARNING);return FALSE;}
    if(!writing){
        const wchar_t *base=wcsrchr(path,L'\\');
        swprintf(name,128,L"%.100ls",base?base+1:path);
        wchar_t *ext=wcsrchr(name,L'.');if(ext && ext!=name)*ext=0;
    }
    return TRUE;
}
