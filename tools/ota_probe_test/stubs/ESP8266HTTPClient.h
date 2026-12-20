#pragma once
#include "Arduino.h"
#include "WiFiClientSecureBearSSL.h"
#include <vector>
#include <cstring>
constexpr int HTTPC_DISABLE_FOLLOW_REDIRECTS=0;
extern std::vector<uint8_t> body;
extern int httpStatus,contentLength;
extern bool stalled,chunked,closed;
extern String auth,requestedUrl;
struct Stream {
    size_t pos=0;
    int available(){return stalled?0:std::min<size_t>(137,body.size()-pos);}
    bool connected(){return stalled||pos<body.size();}
    int read(uint8_t* p,size_t n){n=std::min(n,body.size()-pos);memcpy(p,body.data()+pos,n);pos+=n;return n;}
};
struct HTTPClient {
    Stream stream;
    void setReuse(bool){}
    void setTimeout(int){}
    void setFollowRedirects(int){}
    bool begin(BearSSL::WiFiClientSecure&,const String& url){requestedUrl=url;return true;}
    void collectHeaders(const char*[],size_t){}
    void addHeader(const char* k,const String& v){if(std::strcmp(k,"Authorization")==0)auth=v;}
    int GET(){return httpStatus;}
    int getSize(){return contentLength;}
    String header(const char* k){return chunked&&std::strcmp(k,"Transfer-Encoding")==0?"chunked":"";}
    Stream* getStreamPtr(){return &stream;}
    void end(){closed=true;}
};
