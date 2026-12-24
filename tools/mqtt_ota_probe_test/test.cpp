#include "services/mqtt_ota_probe.h"
#include <openssl/evp.h>
#include <cassert>
#include <string>
#include <iostream>
static std::string hx(unsigned v){char s[9];snprintf(s,sizeof(s),"%08x",v);return s;}
static std::string b64(const std::string& s){unsigned char out[321];int n=EVP_EncodeBlock(out,reinterpret_cast<const unsigned char*>(s.data()),s.size());return std::string(reinterpret_cast<char*>(out),n);}
static std::string sha(const std::string& s){unsigned char d[32];SHA256(reinterpret_cast<const unsigned char*>(s.data()),s.size(),d);std::string h;for(auto c:d){char b[3];snprintf(b,3,"%02x",c);h+=b;}return h;}
struct Writer : MqttOtaWriter {
    std::string data;
    uint32_t size=0;
    unsigned commits=0;
    bool open=false, reject=false, failWrite=false, failFinish=false;
    bool begin(uint32_t n) override { if(reject||open)return false; size=n; data.clear(); open=true; return true; }
    bool write(uint8_t* bytes,size_t n) override {
        if(!open||failWrite||data.size()+n>size)return false;
        data.append(reinterpret_cast<char*>(bytes),n); return true;
    }
    void cancel() override { open=false; }
    bool finish() override { if(!open||data.size()!=size||failFinish)return false; open=false; ++commits; return true; }
};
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
    // Group transfer: missing block, duplicates, a foreign session, stale
    // query replay and final hash comparison without buffering a full group.
    p.reset(); send(begin);
    auto data=[&](size_t off,const std::string& j){
        const auto message="!G"+j+hx(off)+b64(image.substr(off,240));
        p.receive(message.data(),message.size(),1,true); assert(!p.pending());
    };
    auto query=[&](char c){return "!Q"+std::string(32,c)+job;};
    data(0,job); data(0,job); data(480,job); data(240,std::string(32,'f'));
    auto first=send(query('c')); assert(first.find("\"received\":240")!=std::string::npos);
    data(240,job); data(480,job);
    assert(send(query('c'))==first);  // receipt remains snapshot of first query
    for(size_t i=720;i<image.size();i+=240) data(i,job);
    auto end=send(query('d'));
    assert(end.find("\"received\":4097")!=std::string::npos);
    assert(end.find("\"verified\":true")!=std::string::npos);
    assert(send(query('d'))==end);
    assert(!p.active());
    p.expire(30001);
    assert(send(query('e'),30002).find("\"success\":false")!=std::string::npos);
    p.reset(); send("!B"+job+hx(image.size())+std::string(64,'0'));
    for(size_t i=0;i<image.size();i+=240) data(i,job);
    assert(send(query('e')).find("\"success\":false")!=std::string::npos);
    Writer w;
    MqttOtaProbe inst(&w);
    image[0]=char(0xe9);
    const auto ibegin="!I"+job+hx(image.size())+sha(image);
    const auto commit="!C"+std::string(32,'9')+job;
    auto command=[&](const std::string& msg,unsigned t=1){
        inst.receive(msg.data(),msg.size(),t,true);
        char out[176]; assert(inst.reply(out,sizeof(out)));
        return std::string(out);
    };
    auto transfer=[&](){
        for(size_t off=0;off<image.size();off+=240){
            auto msg="!G"+job+hx(off)+b64(image.substr(off,240));
            inst.receive(msg.data(),msg.size(),1,true);
            inst.receive(msg.data(),msg.size(),1,true);
        }
    };
    assert(command(ibegin).find("\"success\":true")!=std::string::npos);
    assert(command(commit).find("\"success\":false")!=std::string::npos);
    transfer();
    assert(w.data.size()==image.size()-1 && w.commits==0 && inst.busy());
    assert(command(query('5')).find("\"verified\":true")!=std::string::npos);
    assert(command("!C"+std::string(32,'8')+std::string(32,'f')).find("\"success\":false")!=std::string::npos);
    assert(w.commits==0);
    assert(command(commit).find("\"success\":true")!=std::string::npos);
    assert(inst.rebootRequested() && w.commits==1 && w.data==image);
    inst.reset(); command(ibegin); transfer(); inst.expire(30001);
    assert(!w.open && w.commits==1 && !inst.busy());
    inst.reset(); command("!I"+job+hx(image.size())+std::string(64,'0')); transfer();
    assert(!w.open && !inst.verified() && w.commits==1);
    assert(command(commit).find("\"success\":false")!=std::string::npos);
    inst.reset(); command(ibegin); w.failWrite=true; transfer();
    assert(!w.open && !inst.verified() && w.commits==1); w.failWrite=false;
    inst.reset(); command(ibegin); transfer(); w.failFinish=true;
    assert(command(commit).find("\"success\":false")!=std::string::npos);
    assert(!inst.rebootRequested() && w.commits==1);
    inst.reset(); w.reject=true;
    assert(command(ibegin).find("\"success\":false")!=std::string::npos);
    std::cout<<"MQTT probe and install tests OK\n";
}
