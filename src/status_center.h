/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <ws2tcpip.h>
#include <iphlpapi.h>

enum { STATUS_ADAPTER_FIRST=2000, STATUS_ADAPTER_LIMIT=9000, STATUS_CLEAR=9001, STATUS_PROBE };
static const wchar_t shield_key[]=L"Software\\MANTRA\\ChickenShield";
#include "shield_probe.h"
typedef void (*StatusPopulate)(HMENU);
typedef struct {const wchar_t *title; StatusPopulate populate;} StatusModule;
static HMENU center_menu;
static GUID *adapter_ids;
static size_t adapter_count;

static void menu_note(HMENU menu,const wchar_t *label){
    AppendMenuW(menu,MF_STRING|MF_GRAYED,0,label);
}
static void network_status(HMENU menu){
    menu_note(menu,L"○ Disabled — protection unavailable in this preview");

    HMENU choices=CreatePopupMenu();
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)choices,L"Preferred adapter (selection only)");
    GUID preferred={0};DWORD bytes=sizeof(preferred);
    LSTATUS result=RegGetValueW(HKEY_CURRENT_USER,shield_key,L"Adapter",RRF_RT_REG_BINARY,NULL,&preferred,&bytes);
    BOOL saved=result==ERROR_SUCCESS && bytes==sizeof(preferred),found=FALSE;
    AppendMenuW(menu,MF_STRING|(saved && !probe_thread?0:MF_GRAYED),STATUS_PROBE,probe_thread?L"Testing selected adapter…":L"Test public IP via OpenDNS (UDP)…");
    if(result!=ERROR_FILE_NOT_FOUND && !saved)menu_note(choices,L"Could not read adapter preference");
    free(adapter_ids);adapter_ids=NULL;adapter_count=0;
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
        {L"ChickenShield / Network",network_status},{L"Music servers",music_status},
        {L"Metadata APIs",metadata_status},{L"Audio engine",engine_status}
    };
    while(GetMenuItemCount(center_menu)>0)DeleteMenu(center_menu,0,MF_BYPOSITION);
    for(size_t i=0;i<sizeof(modules)/sizeof(*modules);i++){
        HMENU details=CreatePopupMenu();
        if(details){modules[i].populate(details);AppendMenuW(center_menu,MF_POPUP,(UINT_PTR)details,modules[i].title);}
    }
}
static BOOL save_adapter_command(HWND owner,UINT cmd){
    LSTATUS result;
    if(cmd==STATUS_CLEAR){
        result=RegDeleteKeyValueW(HKEY_CURRENT_USER,shield_key,L"Adapter");
        if(result==ERROR_FILE_NOT_FOUND)result=ERROR_SUCCESS;
    }else if(cmd>=STATUS_ADAPTER_FIRST && cmd-STATUS_ADAPTER_FIRST<adapter_count){
        result=RegSetKeyValueW(HKEY_CURRENT_USER,shield_key,L"Adapter",REG_BINARY,&adapter_ids[cmd-STATUS_ADAPTER_FIRST],sizeof(GUID));
    }else return FALSE;
    if(result!=ERROR_SUCCESS)MessageBoxW(owner,L"Windows could not save the adapter preference.",L"Network settings",MB_ICONERROR);
    return TRUE;
}
