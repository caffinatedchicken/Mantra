// SPDX-License-Identifier: GPL-3.0-or-later
package main

import (
    "crypto/ecdsa"
    "crypto/elliptic"
    "crypto/rand"
    "crypto/tls"
    "crypto/x509"
    "math/big"
    "net"
    "net/http"
    "os"
    "time"
)

// Publish only the disposable public certificate to the runner. The TLS
// listener is inside the authenticated tunnel, including its IPv6 address.
func serveHTTPS(listeners []net.Listener, certFile string) error {
    key,err:=ecdsa.GenerateKey(elliptic.P256(),rand.Reader);if err!=nil{return err}
    spec:=&x509.Certificate{SerialNumber:big.NewInt(48),NotBefore:time.Now().Add(-time.Hour),NotAfter:time.Now().Add(time.Hour),
        DNSNames:[]string{"mantra-nas.invalid"},IPAddresses:[]net.IP{net.ParseIP("fd37:97c3::78")},
        ExtKeyUsage:[]x509.ExtKeyUsage{x509.ExtKeyUsageServerAuth},KeyUsage:x509.KeyUsageDigitalSignature|x509.KeyUsageCertSign,
        BasicConstraintsValid:true,IsCA:true}
    der,err:=x509.CreateCertificate(rand.Reader,spec,spec,&key.PublicKey,key);if err!=nil{return err}
    if err=os.WriteFile(certFile,der,0600);err!=nil{return err}
    cfg:=&tls.Config{MinVersion:tls.VersionTLS12,Certificates:[]tls.Certificate{{Certificate:[][]byte{der},PrivateKey:key}}}
    for _,l:=range listeners{
        server:=&http.Server{ReadHeaderTimeout:5*time.Second, Handler:http.HandlerFunc(func(w http.ResponseWriter,r *http.Request){
            if r.URL.Path!="/test" || (r.Method!="GET" && r.Method!="POST"){http.NotFound(w,r);return}
            w.Header().Set("Content-Type","application/octet-stream");w.Write([]byte("MANTRA:"+r.Method))
        })}
        go server.Serve(tls.NewListener(l,cfg))
    }
    return nil
}
