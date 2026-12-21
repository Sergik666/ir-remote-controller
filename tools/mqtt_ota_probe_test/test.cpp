#include "services/mqtt_ota_probe.h"
#include <openssl/evp.h>
#include <cassert>
#include <string>
#include <iostream>
static std::string hx(unsigned v){char s[9];snprintf(s,sizeof(s),"%08x",v);return s;}
static std::string b64(const std::string& s){unsigned char out[321];int n=EVP_EncodeBlock(out,reinterpret_cast<const unsigned char*>(s.data()),s.size());return std::string(reinterpret_cast<char*>(out),n);}
static std::string sha(const std::string& s){unsigned char d[32];SHA256(reinterpret_cast<const unsigned char*>(s.data()),s.size(),d);std::string h;for(auto c:d){char b[3];snprintf(b,3,"%02x",c);h+=b;}return h;}
int main(){
    MqttOtaProbe p; std::string image(4097,0);
    for(size_t i=0;i<image.size();++i) image[i]=i%256;
    const std::string job(32,'a');
    const std::string begin="!B"+job+hx(image.size())+sha(image);
    auto send=[&](const std::string& s,unsigned t=1,bool allowed=true){p.receive(s.data(),s.size(),t,allowed);char reply[160];assert(p.reply(reply,sizeof(reply)));return std::string(reply);};
    assert(send(begin,1,false).find("\"success\":false")!=std::string::npos);
    p.reset();
    assert(send(begin).find("\"success\":true")!=std::string::npos);
    assert(p.active());
    for(size_t i=0;i<image.size();i+=240){
        std::string chunk="!D"+std::string(24,'b')+hx(i)+job+hx(i)+b64(image.substr(i,240));
        auto r=send(chunk);assert(r.find("\"success\":true")!=std::string::npos);
        assert(send(chunk)==r);
        assert((r.find("\"verified\":true")!=std::string::npos)==(i+240>=image.size()));
    }
    assert(!p.active());
    p.reset(); send(begin); p.expire(30001); assert(!p.active());
    p.reset(); send(begin); assert(send("!D"+std::string(32,'c')+job+hx(1)+b64(image.substr(0,240))).find("\"success\":false")!=std::string::npos);assert(!p.active());
    p.reset(); send("!B"+job+hx(image.size())+std::string(64,'0'));
    std::string r;
    for(size_t i=0;i<image.size();i+=240) r=send("!D"+std::string(24,'b')+hx(i)+job+hx(i)+b64(image.substr(i,240)));
    assert(r.find("\"success\":false")!=std::string::npos);assert(!p.active());
    std::cout<<"MQTT probe tests OK\n";
}
