/* SPDX-License-Identifier: GPL-3.0-or-later
   User-triggered diagnostic only. Both the local address and unicast interface
   are fixed before connecting. No system resolver, proxy or second adapter. */
#include <bcrypt.h>
typedef struct { GUID adapter; HWND owner; wchar_t result[320]; } ShieldProbe;
static HANDLE probe_thread;
static ShieldProbe probe_data;
#define WM_SHIELD_RESULT (WM_APP+79)

static BOOL observe_endpoint(const GUID *guid,int family,const wchar_t *address,USHORT port,wchar_t *out,size_t cap){
    NET_LUID luid;
    if(ConvertInterfaceGuidToLuid(guid,&luid)!=NO_ERROR)return FALSE;
    MIB_IF_ROW2 row={0};row.InterfaceLuid=luid;
    if(GetIfEntry2(&row)!=NO_ERROR || row.OperStatus!=IfOperStatusUp)return FALSE;
    SOCKADDR_INET remote={0},source={0};remote.si_family=(ADDRESS_FAMILY)family;
    if(family==AF_INET){
        remote.Ipv4.sin_port=htons(port);
        if(InetPtonW(AF_INET,address,&remote.Ipv4.sin_addr)!=1)return FALSE;
    }else{
        remote.Ipv6.sin6_port=htons(port);
        if(InetPtonW(AF_INET6,address,&remote.Ipv6.sin6_addr)!=1)return FALSE;
    }
    MIB_IPFORWARD_ROW2 route={0};
    if(GetBestRoute2(&luid,0,NULL,&remote,0,&route,&source)!=NO_ERROR || route.InterfaceLuid.Value!=luid.Value)return FALSE;
    SOCKET sock=socket(family,SOCK_DGRAM,IPPROTO_UDP);
    if(sock==INVALID_SOCKET)return FALSE;
    DWORD index=family==AF_INET?htonl(row.InterfaceIndex):row.InterfaceIndex;
    int len=family==AF_INET?sizeof(SOCKADDR_IN):sizeof(SOCKADDR_IN6);
    DWORD timeout=2200;
    BOOL ok=FALSE;
    DWORD accepted=0;int accepted_size=sizeof(accepted);
    if(setsockopt(sock,family==AF_INET?IPPROTO_IP:IPPROTO_IPV6,family==AF_INET?IP_UNICAST_IF:IPV6_UNICAST_IF,(const char*)&index,sizeof(index)) ||
       getsockopt(sock,family==AF_INET?IPPROTO_IP:IPPROTO_IPV6,family==AF_INET?IP_UNICAST_IF:IPV6_UNICAST_IF,(char*)&accepted,&accepted_size) ||
       accepted_size!=sizeof(accepted) || accepted!=row.InterfaceIndex ||
       setsockopt(sock,SOL_SOCKET,SO_RCVTIMEO,(const char*)&timeout,sizeof(timeout)) ||
       setsockopt(sock,SOL_SOCKET,SO_SNDTIMEO,(const char*)&timeout,sizeof(timeout)) ||
       bind(sock,(struct sockaddr*)&source,len) || connect(sock,(struct sockaddr*)&remote,len))goto done;
    unsigned char q[]={0,0,1,0,0,1,0,0,0,0,0,0,4,'m','y','i','p',7,'o','p','e','n','d','n','s',3,'c','o','m',0,0,1,0,1};
    if(family==AF_INET6)q[sizeof(q)-3]=28;
    if(BCryptGenRandom(NULL,q,2,BCRYPT_USE_SYSTEM_PREFERRED_RNG)!=0)goto done;
    if(send(sock,(const char*)q,sizeof(q),0)!=(int)sizeof(q))goto done;
    unsigned char ans[512];int n=recv(sock,(char*)ans,sizeof(ans),0);
    int bytes=family==AF_INET?4:16;
    if(n<(int)sizeof(q)+12+bytes || memcmp(ans,q,2) || !(ans[2]&0x80) || (ans[2]&0x7a) ||
        (ans[3]&15) || ans[4] || ans[5]!=1 || !(ans[6]||ans[7]) || memcmp(ans+12,q+12,sizeof(q)-12))goto done;
    const unsigned char *rr=ans+sizeof(q);
    if(rr[0]!=0xc0 || rr[1]!=12 || memcmp(rr+2,q+sizeof(q)-4,4) || rr[10] || rr[11]!=bytes)goto done;
    ok=InetNtopW(family,(void*)(rr+12),out,cap)!=NULL;
done:
    closesocket(sock);
    return ok;
}
static DWORD WINAPI run_probe(void *arg){
    ShieldProbe *probe=arg;WSADATA wsa;
    wchar_t v4[64]=L"No reply",v6[64]=L"No reply";
    if(!WSAStartup(MAKEWORD(2,2),&wsa)){
        observe_endpoint(&probe->adapter,AF_INET,L"208.67.222.222",53,v4,64);
        observe_endpoint(&probe->adapter,AF_INET6,L"2620:119:35::35",53,v6,64);
        WSACleanup();
    }
    swprintf(probe->result,320,L"Public IP reported by OpenDNS\nIPv4: %ls\nIPv6: %ls\n\nThis result covers the test connection only. Full traffic protection is unverified.",v4,v6);
    PostMessageW(probe->owner,WM_SHIELD_RESULT,0,0);return 0;
}
static void start_probe(HWND owner){
    if(probe_thread)return;
    DWORD size=sizeof(GUID);
    if(RegGetValueW(HKEY_CURRENT_USER,shield_key,L"Adapter",RRF_RT_REG_BINARY,NULL,&probe_data.adapter,&size)!=ERROR_SUCCESS || size!=sizeof(GUID))return;
    probe_data.owner=owner;
    probe_thread=CreateThread(NULL,0,run_probe,&probe_data,0,NULL);
    if(!probe_thread)MessageBoxW(owner,L"Could not start the network test.",L"Public IP test",MB_ICONERROR);
}
