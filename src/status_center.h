/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <ws2tcpip.h>
#include <iphlpapi.h>

enum { STATUS_ADAPTER_FIRST=2000, STATUS_ADAPTER_LIMIT=9000, STATUS_CLEAR=9001, STATUS_PROBE, STATUS_PROXY_ON, STATUS_PROXY_OFF };
#include "shield_web_policy.h"
#include "shield_probe.h"
#include "shield_source.h"
typedef void (*StatusPopulate)(HMENU);
static GUID *adapter_ids;
typedef enum { STATUS_DISABLED, STATUS_CHECKING, STATUS_FAILED, STATUS_VERIFIED } ModuleState;
typedef struct {const wchar_t *title; StatusPopulate populate; ModuleState (*state)(void); const wchar_t *help;} StatusModule;
static HBITMAP status_leds[4];
static HBITMAP status_led(ModuleState state){
    if(status_leds[state])return status_leds[state];
    const COLORREF colors[]={RGB(133,133,133),RGB(223,170,54),RGB(213,73,68),RGB(65,166,97)};
    HDC screen=GetDC(NULL),dc=CreateCompatibleDC(screen);
    HBITMAP image=CreateCompatibleBitmap(screen,16,16);
    if(dc && image){
        HGDIOBJ old=SelectObject(dc,image);RECT r={0,0,16,16};
        FillRect(dc,&r,GetSysColorBrush(COLOR_MENU));
        SelectObject(dc,GetStockObject(DC_BRUSH));SetDCBrushColor(dc,colors[state]);
        SelectObject(dc,GetStockObject(NULL_PEN));Ellipse(dc,3,3,13,13);
        SelectObject(dc,old);status_leds[state]=image;
    }else if(image)DeleteObject(image);
    if(dc)DeleteDC(dc);ReleaseDC(NULL,screen);return status_leds[state];
}
__declspec(dllimport) int ShieldConnectionStatus(const GUID*);
static ModuleState shield_state(void){
    GUID adapter;
    ShieldRoute route=shield_route(&adapter);
    if(route==ROUTE_SYSTEM)return STATUS_DISABLED;
    if(route==ROUTE_CLUCKIFY)return stream_light_state()==LINK_PROXY_FAILED?STATUS_FAILED:STATUS_CHECKING;
    MIB_IF_ROW2 row={0};
    if(route!=ROUTE_ADAPTER || ConvertInterfaceGuidToLuid(&adapter,&row.InterfaceLuid)!=NO_ERROR ||
       GetIfEntry2(&row)!=NO_ERROR || row.OperStatus!=IfOperStatusUp)return STATUS_FAILED;
    if(probe_thread)return STATUS_CHECKING;
    HANDLE lock=web_policy_lock();
    if(!lock)return STATUS_CHECKING;
    int state=0;
    const wchar_t *markers[]={L"web-runtime-used-v1",L"native-network-active-v1"};
    BOOL clear=pending_web_count()==0;
    for(unsigned i=0;clear && i<2;i++){
        wchar_t name[256];
        if(!policy_name(markers[i],name)){clear=FALSE;break;}
        HANDLE handle=OpenEventW(SYNCHRONIZE,FALSE,name);
        clear=!handle && GetLastError()==ERROR_FILE_NOT_FOUND;
        if(handle)CloseHandle(handle);
    }
    if(clear)state=ShieldConnectionStatus(&adapter);
    web_policy_unlock(lock);
    if(state>0)return STATUS_VERIFIED;
    return state<0?STATUS_FAILED:STATUS_CHECKING;
}
static ModuleState server_state(void){
    switch(stream_light_state()){
        case LINK_OPENING:return STATUS_CHECKING;
        case LINK_HTTPS:return STATUS_VERIFIED;
        case LINK_PROXY_FAILED:case LINK_FAILED:case LINK_HTTP_BLOCKED:case LINK_TLS_ERROR:return STATUS_FAILED;
        default:return STATUS_DISABLED;
    }
}
static void free_status_center(void){
    free(adapter_ids);
    for(size_t i=0;i<4;i++)if(status_leds[i])DeleteObject(status_leds[i]);
}
static HMENU center_menu;

static size_t adapter_count;

static void menu_note(HMENU menu,const wchar_t *label){
    AppendMenuW(menu,MF_STRING|MF_GRAYED,0,label);
}
static BOOL status_menu_visible;
static ModuleState shown_network_state;
static const wchar_t *network_label(ModuleState state){
    GUID adapter;
    if(shield_route(&adapter)==ROUTE_CLUCKIFY)
        return state==STATUS_FAILED?L"CLUCKIFY Proxy Lock: ON — connection failed, direct access disabled":
            L"CLUCKIFY Proxy Lock: ON (127.0.0.1:3687)";
    switch(state){
        case STATUS_DISABLED:return L"Disabled — no adapter selected";
        case STATUS_FAILED:return L"Adapter unavailable — protected connections blocked";
        case STATUS_VERIFIED:return L"Active native connections checked on selected adapter";
        default:return L"Adapter selected — idle or connection unverified";
    }
}
static void refresh_network_indicator(void){
    if(!status_menu_visible)return;
    ModuleState state=shield_state();
    if(state==shown_network_state)return;
    MENUITEMINFOW info={0};info.cbSize=sizeof(info);info.fMask=MIIM_BITMAP;
    info.hbmpItem=status_led(state);
    SetMenuItemInfoW(center_menu,0,TRUE,&info);
    info.fMask=MIIM_STRING;info.dwTypeData=(LPWSTR)network_label(state);
    SetMenuItemInfoW(GetSubMenu(center_menu,0),0,TRUE,&info);
    shown_network_state=state;
}
static void network_status(HMENU menu){
    shown_network_state=shield_state();
    menu_note(menu,network_label(shown_network_state));

    switch(shield_source(thread ? playing_path : NULL)){
        case SHIELD_UNC:menu_note(menu,L"Playing from a network share");break;
        case SHIELD_NETWORK_DRIVE:menu_note(menu,L"Playing from a mapped network drive");break;
        case SHIELD_SERVER:menu_note(menu,L"Music server");break;
        default:break;
    }
    GUID preferred={0};
    ShieldRoute route=shield_route(&preferred);
    free(adapter_ids);adapter_ids=NULL;adapter_count=0;
    if(route==ROUTE_CLUCKIFY){
        menu_note(menu,L"Verify VPN in CLUCKIFY.");
        AppendMenuW(menu,MF_STRING,STATUS_PROXY_OFF,L"Disable CLUCKIFY Proxy Lock…");
        menu_note(menu,L"Psychedelic Mode uses the offline sandbox.");
        menu_note(menu,L"SMB and adapter tests are unavailable. Lyrics uses CLUCKIFY on request.");
        return;
    }
    HMENU choices=CreatePopupMenu();
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)choices,L"Adapter for protected network requests");
    AppendMenuW(menu,MF_STRING,STATUS_PROXY_ON,L"Enable CLUCKIFY Proxy Lock (127.0.0.1:3687)…");
    BOOL saved=route==ROUTE_ADAPTER,found=FALSE;
    AppendMenuW(menu,MF_STRING|(saved && !probe_thread?0:MF_GRAYED),STATUS_PROBE,probe_thread?L"Testing selected adapter…":L"Test public IP via OpenDNS (UDP)…");
    if(saved){
        menu_note(menu,L"Selected adapter applies to SMB, DNS and native HTTPS requests.");
        menu_note(menu,L"Psychedelic Mode runs offline. Lyrics uses this adapter on request.");
    }
    if(route==ROUTE_BLOCKED)menu_note(choices,L"Could not read adapter preference");
    MIB_IF_TABLE2 *table=NULL;
    if(GetIfTable2(&table)!=NO_ERROR){menu_note(choices,L"Windows could not enumerate adapters");}
    else{
        adapter_ids=calloc(table->NumEntries,sizeof(*adapter_ids));
        for(ULONG i=0;adapter_ids && i<table->NumEntries && adapter_count<STATUS_ADAPTER_LIMIT-STATUS_ADAPTER_FIRST;i++){
            const MIB_IF_ROW2 *row=&table->Table[i];
            if(row->Type==IF_TYPE_SOFTWARE_LOOPBACK)continue;
            BOOL selected=saved && IsEqualGUID(&row->InterfaceGuid,&preferred);
            wchar_t label[640];swprintf(label,640,L"%ls (%ls)",row->Alias,row->OperStatus==IfOperStatusUp?L"up":L"down");
            if(AppendMenuW(choices,MF_STRING|(selected?MF_CHECKED:0),STATUS_ADAPTER_FIRST+adapter_count,label)){
                adapter_ids[adapter_count++]=row->InterfaceGuid;
                if(selected)found=TRUE;
            }
        }
        FreeMibTable(table);
    }
    if(saved && !found){
        wchar_t guid[40],label[128];StringFromGUID2(&preferred,guid,40);
        swprintf(label,128,L"Saved adapter offline: %ls",guid);menu_note(choices,label);
    }
    AppendMenuW(choices,MF_STRING,STATUS_CLEAR,L"Clear preference");
}
static void music_status(HMENU menu){
    int state=stream_light_state();
    Lamps lamps=stream_lamps(state);
    wchar_t info[128];swprintf(info,128,L"Current stream: %ls %ls",state==LINK_IDLE?L"idle":lamps.link,lamps.tls);
    menu_note(menu,info);
    if(state==LINK_PROXY_FAILED)menu_note(menu,L"Check CLUCKIFY on 127.0.0.1:3687. Direct access is disabled.");
    AppendMenuW(menu,MF_STRING,NAVIDROME,L"Navidrome settings…");
    AppendMenuW(menu,MF_STRING,AMPACHE,L"Ampache settings…");
}
static void metadata_status(HMENU menu){
    menu_note(menu,L"Availability checked during lookup");
    AppendMenuW(menu,MF_STRING,RABBIT,L"Rabbit Hole / provider settings…");
}
static void engine_status(HMENU menu){
    menu_note(menu,thread?(job.paused?L"Paused":L"Playback session open"):L"Idle");
    AppendMenuW(menu,MF_STRING|(show_path?MF_CHECKED:0),SHOW_SIGNAL_PATH,L"Show Signal Path");
}
static void populate_status_center(void){
    static const StatusModule modules[]={
        {L"ChickenShield / Network",network_status,shield_state,L"Network-share adapter and a user-triggered connection test"},
        {L"Music servers",music_status,server_state,L"Indicator describes TLS on the current audio request"},
        {L"Metadata APIs",metadata_status,NULL,L"Provider availability and discovery settings"},
        {L"Audio engine",engine_status,NULL,L"Playback session and output details"}
    };
    while(GetMenuItemCount(center_menu)>0)DeleteMenu(center_menu,0,MF_BYPOSITION);
    for(size_t i=0;i<sizeof(modules)/sizeof(*modules);i++){
        HMENU details=CreatePopupMenu();
        if(!details)continue;
        modules[i].populate(details);
        AppendMenuW(details,MF_SEPARATOR,0,NULL);menu_note(details,modules[i].help);
        if(!AppendMenuW(center_menu,MF_POPUP,(UINT_PTR)details,modules[i].title)){DestroyMenu(details);continue;}
        if(modules[i].state){
            MENUITEMINFOW info={0};info.cbSize=sizeof(info);info.fMask=MIIM_BITMAP;
            info.hbmpItem=status_led(i==0?shown_network_state:modules[i].state());
            SetMenuItemInfoW(center_menu,GetMenuItemCount(center_menu)-1,TRUE,&info);
        }
    }
}
static BOOL save_adapter_command(HWND owner,UINT cmd){
    LSTATUS result;
    if(cmd==STATUS_PROXY_ON || cmd==STATUS_PROXY_OFF){
        BOOL enable=cmd==STATUS_PROXY_ON;
        const WCHAR *message=enable?
            L"Send native HTTPS only through 127.0.0.1:3687? This replaces any selected adapter. Configure VPN and app enforcement in CLUCKIFY first.\n\nPsychedelic Mode will run offline. SMB will be unavailable. Lyrics uses CLUCKIFY on request. Local music and cached tracks remain available.":
            L"Disable Proxy Lock and return to Windows network settings? Direct connections may be possible. No adapter will be selected.";
        if(MessageBoxW(owner,message,L"ChickenShield",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)!=IDYES)return TRUE;
        result=select_shield_route(owner,enable?ROUTE_CLUCKIFY:ROUTE_SYSTEM,NULL,!enable);
    }else if(cmd==STATUS_CLEAR){
        result=select_shield_route(owner,ROUTE_SYSTEM,NULL,FALSE);
    }else if(cmd>=STATUS_ADAPTER_FIRST && cmd-STATUS_ADAPTER_FIRST<adapter_count){
        result=select_shield_route(owner,ROUTE_ADAPTER,&adapter_ids[cmd-STATUS_ADAPTER_FIRST],FALSE);
    }else return FALSE;
    if(result!=ERROR_SUCCESS && result!=ERROR_BUSY)MessageBoxW(owner,L"Windows could not save the network preference.",L"Network settings",MB_ICONERROR);
    return TRUE;
}
