/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <windows.h>
#include <wincrypt.h>

// Use Windows' trust and SSL policies, with peer intermediates in a temporary
// store. Chain construction may consult the local cache only.
static BOOL verify_server(const WCHAR *host,const BYTE *data,DWORD size) {
    HCERTSTORE store=CertOpenStore(CERT_STORE_PROV_MEMORY,0,0,CERT_STORE_CREATE_NEW_FLAG,NULL);
    if(!store)return FALSE;
    PCCERT_CONTEXT leaf=NULL;
    PCCERT_CHAIN_CONTEXT chain=NULL;
    BOOL valid=FALSE;
    while(size){
        if(size<4)goto done;
        DWORD n=((DWORD)data[0]<<24)|((DWORD)data[1]<<16)|((DWORD)data[2]<<8)|data[3];
        size-=4;data+=4;
        if(!n || n>size || !CertAddEncodedCertificateToStore(store,X509_ASN_ENCODING,data,n,
           CERT_STORE_ADD_ALWAYS,leaf?NULL:&leaf))goto done;
        data+=n;size-=n;
    }
    if(!leaf)goto done;
    CERT_CHAIN_PARA params={0};params.cbSize=sizeof(params);
    LPSTR oid=szOID_PKIX_KP_SERVER_AUTH;
    params.RequestedUsage.Usage.cUsageIdentifier=1;
    params.RequestedUsage.Usage.rgpszUsageIdentifier=&oid;
    DWORD flags=CERT_CHAIN_CACHE_ONLY_URL_RETRIEVAL|CERT_CHAIN_DISABLE_AUTH_ROOT_AUTO_UPDATE|
                CERT_CHAIN_DISABLE_AIA|CERT_CHAIN_REVOCATION_CHECK_CACHE_ONLY;
    if(!CertGetCertificateChain(NULL,leaf,NULL,store,&params,flags,NULL,&chain))goto done;
    SSL_EXTRA_CERT_CHAIN_POLICY_PARA ssl={0};ssl.cbSize=sizeof(ssl);
    ssl.dwAuthType=AUTHTYPE_SERVER;ssl.pwszServerName=(LPWSTR)host;
    CERT_CHAIN_POLICY_PARA policy={0};policy.cbSize=sizeof(policy);policy.pvExtraPolicyPara=&ssl;
    CERT_CHAIN_POLICY_STATUS result={0};result.cbSize=sizeof(result);
    valid=CertVerifyCertificateChainPolicy(CERT_CHAIN_POLICY_SSL,chain,&policy,&result) && result.dwError==0;
done:
    if(chain)CertFreeCertificateChain(chain);
    if(leaf)CertFreeCertificateContext(leaf);
    CertCloseStore(store,0);
    return valid;
}
