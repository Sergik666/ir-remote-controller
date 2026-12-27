#include "platform/esp32c3_mqtt_ota_writer.h"
#include <Arduino.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <openssl/evp.h>
#include <cassert>
#include <string>
#include <iostream>
uint32_t clockMs=0;
ESPClass ESP; SerialClass Serial; WiFiClass WiFi; UpdateClass Update;
esp_partition_t runningPartition={"app0",1310720},nextPartition={"app1",1310720};
bool hasNext=true;
static std::string hx(unsigned v){char s[9];snprintf(s,sizeof(s),"%08x",v);return s;}
static std::string b64(const std::string& s){unsigned char out[801];int n=EVP_EncodeBlock(out,reinterpret_cast<const unsigned char*>(s.data()),s.size());return std::string(reinterpret_cast<char*>(out),n);}
static std::string sha(const std::string& s){unsigned char d[32];SHA256(reinterpret_cast<const unsigned char*>(s.data()),s.size(),d);std::string h;for(auto c:d){char b[3];snprintf(b,3,"%02x",c);h+=b;}return h;}
int main(){
    ESP.heap=167000;ESP.block=135000;
    C3MqttOtaWriter w; MqttOtaProbe p(&w);
    std::string image(1089025,'x'); image[0]=char(0xe9);image[12]=5;image[13]=0;
    image[32]=0x32;image[33]=0x54;image[34]=char(0xcd);image[35]=char(0xab);
    const std::string job(32,'a'), commit="!C"+std::string(32,'c')+job, query="!Q"+std::string(32,'d')+job;
    auto send=[&](const std::string& s,bool allowed=true){p.receive(s.data(),s.size(),1,allowed);char reply[176];assert(p.reply(reply,sizeof(reply)));return std::string(reply);};
    auto ok=[](const std::string& r){return r.find("\"success\":true")!=std::string::npos;};
    size_t blockSize=240;
    auto start=[&](char op){return send("!"+std::string(1,op)+job+hx(image.size())+sha(image)+(blockSize==600?hx(blockSize):""));};
    auto block=[&](size_t off){auto s="!G"+job+hx(off)+b64(image.substr(off,blockSize));p.receive(s.data(),s.size(),1,true);assert(!p.pending());};
    auto transfer=[&](){for(size_t off=0;off<image.size();off+=blockSize)block(off);};
    // Actual C3-size image exceeds old D1 cap. Probe never touches Update.
    assert(ok(start('B')));transfer();assert(p.verified()&&!Update.running&&Update.installed==0);
    assert(ok(send(query)));p.reset();
    assert(!ok(send("!B"+job+hx(1310721)+std::string(64,'0'))));p.reset();
    hasNext=false;assert(!ok(start('I')));p.reset();hasNext=true;
    nextPartition.size=1000000;assert(!ok(start('I')));p.reset();nextPartition.size=1310720;
    Update.running=true;assert(!ok(start('I')));p.reset();Update.running=false;
    assert(ok(start('I')));image[12]=0;block(0);assert(!Update.running&&!p.verified()&&Update.received==0);p.reset();image[12]=5;
    assert(ok(start('I')));image[32]=0;block(0);assert(!Update.running&&Update.received==0);p.reset();image[32]=0x32;
    assert(ok(start('I')));block(0);p.expire(30001);assert(!Update.running&&!p.busy());
    assert(ok(start('I')));block(0);p.reset();assert(!Update.running);
    assert(ok(start('I')));Update.failWrite=true;block(0);assert(!Update.running);Update.failWrite=false;p.reset();
    assert(ok(send("!I"+job+hx(image.size())+std::string(64,'0'))));transfer();assert(!p.verified()&&!Update.running);p.reset();
    assert(ok(start('I')));transfer();assert(p.verified()&&p.busy()&&Update.received==image.size()-1);
    Update.failEnd=true;assert(!ok(send(commit)));assert(!Update.running&&!p.rebootRequested());Update.failEnd=false;p.reset();
    // Fast mode rejects unknown sizes, gaps and duplicate offsets, and accepts
    // a legacy BEGIN after a fast test. Includes a partial padded final block.
    assert(!ok(send("!B"+job+hx(image.size())+sha(image)+hx(601))));p.reset();
    blockSize=600;
    assert(ok(start('B')));
    block(600);assert(p.received()==0);
    auto oversized="!G"+job+hx(0)+std::string(804,'A');
    p.receive(oversized.data(),oversized.size(),1,true);assert(p.received()==0);
    block(0);block(0);assert(p.received()==600);
    transfer();assert(p.verified()&&!Update.running&&Update.installed==0);p.reset();
    blockSize=240;
    assert(ok(start('B')));transfer();assert(p.verified());p.reset();
    blockSize=600;
    assert(ok(start('I')));assert(!ok(send(commit)));transfer();assert(Update.received==image.size()-1&&Update.installed==0);
    assert(ok(send(query)));assert(ok(send(commit)));assert(p.rebootRequested()&&Update.installed==1);
    std::cout<<"C3 remote OTA: full-size SHA256, no-flash probe, target/size/busy gates, abort, hash mismatch, two-phase commit passed\n";
}
