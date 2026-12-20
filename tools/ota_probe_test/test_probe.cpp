#include "services/ota_probe.h"
#include <ESP8266HTTPClient.h>
#include <bearssl/bearssl.h>
#include <cassert>
#include <iostream>
unsigned long clockMs=0;
EspFake ESP;SerialFake Serial;
std::vector<uint8_t> body(4096,0);
int httpStatus=200,contentLength=4096;
bool stalled=false,chunked=false,closed=false;
String auth,requestedUrl;
int main(){
    body[0]=0xe9;
    OtaProbeRequest req;
    req.size=body.size();
    strcpy(req.token,"0123456789abcdef0123456789abcdef");
    uint8_t digest[32];
    SHA256(body.data(),body.size(),digest);
    for(size_t i=0;i<32;++i)snprintf(req.sha256+i*2,3,"%02x",digest[i]);
    BearSSL::WiFiClientSecure client;
    uint32_t got=0;
    assert(otaProbeConfigured());
    assert(strcmp(runOtaProbe(client,req,got),"verified")==0&&got==4096&&closed);
    assert(requestedUrl=="https://ir.example.com/api/ota/probe");
    assert(auth=="Bearer 0123456789abcdef0123456789abcdef");
    body[100]=1;assert(strcmp(runOtaProbe(client,req,got),"hash_mismatch")==0);
    body[0]=0;assert(strcmp(runOtaProbe(client,req,got),"invalid_image")==0);body[0]=0xe9;
    contentLength=4000;assert(strcmp(runOtaProbe(client,req,got),"invalid_response")==0);contentLength=4096;
    chunked=true;assert(strcmp(runOtaProbe(client,req,got),"invalid_response")==0);chunked=false;
    httpStatus=403;assert(strcmp(runOtaProbe(client,req,got),"http_rejected")==0);httpStatus=200;
    body.resize(1000);assert(strcmp(runOtaProbe(client,req,got),"incomplete_download")==0);
    stalled=true;assert(strcmp(runOtaProbe(client,req,got),"download_timeout")==0);stalled=false;
    ESP.heap=20000;assert(strcmp(runOtaProbe(client,req,got),"insufficient_heap")==0);
    std::cout<<"OTA HTTPS probe host tests passed (mock TLS/HTTP, real SHA-256).\n";
}
