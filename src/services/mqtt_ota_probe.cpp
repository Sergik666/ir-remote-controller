#include "services/mqtt_ota_probe.h"
namespace {
int digit(char c) { return c >= '0' && c <= '9' ? c-'0' : c >= 'a' && c <= 'f' ? c-'a'+10 : -1; }
bool hex(const char* p, size_t n) { for (size_t i=0;i<n;++i) if (digit(p[i])<0) return false; return true; }
uint32_t number(const char* p) { uint32_t v=0; for(int i=0;i<8;++i) v=(v<<4)|digit(p[i]); return v; }
int b64(char c) {
    if(c>='A'&&c<='Z') return c-'A';
    if(c>='a'&&c<='z') return c-'a'+26;
    if(c>='0'&&c<='9') return c-'0'+52;
    return c=='+'?62:c=='/'?63:-1;
}
size_t decode(const char* p,size_t n,uint8_t* out) {
    if(!n||n%4||n>320) return 0;
    size_t k=0;
    for(size_t i=0;i<n;i+=4) {
        int a=b64(p[i]),b=b64(p[i+1]),c=b64(p[i+2]),d=b64(p[i+3]);
        if(a<0||b<0) return 0;
        if(c<0) {
            if(p[i+2]!='='||p[i+3]!='='||i+4!=n||(b&15)) return 0;
            out[k++]=(a<<2)|(b>>4); break;
        }
        out[k++]=(a<<2)|(b>>4);
        if(d<0) {
            if(p[i+3]!='='||i+4!=n||(c&3)) return 0;
            out[k++]=(b<<4)|(c>>2); break;
        }
        out[k++]=(b<<4)|(c>>2); out[k++]=(c<<6)|d;
    }
    return k;
}
}
void MqttOtaProbe::receive(const char* p,size_t n,uint32_t now,bool allowed) {
    expire(now);
    if(pending_||n<34||p[0]!='!'||(p[1]!='B'&&p[1]!='D')||!hex(p+2,32)) return;
    // Duplicate of most recent request: return cached receipt, never re-hash.
    if(lastId_[0]&&!memcmp(lastId_,p+2,32)) { pending_=true; return; }
    memcpy(lastId_,p+2,32); lastId_[32]=0;
    begin_=p[1]=='B'; pending_=true; success_=verified_=false;
    if(begin_) {
        if(!allowed||active_||n!=106||!hex(p+34,72)) return;
        const uint32_t size=number(p+34);
        if(size<4096||size>1044464) return;
        memcpy(job_,p+2,32); job_[32]=0;
        for(size_t i=0;i<32;++i) expected_[i]=(digit(p[42+i*2])<<4)|digit(p[43+i*2]);
        size_=size; received_=0; touched_=now; active_=true;
        br_sha256_init(&hash_); success_=true; return;
    }
    if(!active_||n<78||n>394||memcmp(job_,p+34,32)||!hex(p+66,8)) return;
    if(number(p+66)!=received_) { active_=false; return; }
    uint8_t bytes[BLOCK];
    const size_t len=decode(p+74,n-74,bytes);
    if(!len||len>size_-received_||len!=(size_-received_>BLOCK?BLOCK:size_-received_)) { active_=false; return; }
    br_sha256_update(&hash_,bytes,len); received_+=len; touched_=now;
    success_=true;
    if(received_==size_) {
        uint8_t actual[32]; br_sha256_out(&hash_,actual);
        active_=false; verified_=memcmp(actual,expected_,32)==0; success_=verified_;
    }
}
bool MqttOtaProbe::reply(char* out,size_t n) {
    if(!pending_) return false;
    pending_=false;
    const int count=snprintf(out,n,"{\"request_id\":\"%s\",\"success\":%s,\"action\":\"ota_mqtt_%s\",\"received\":%lu,\"verified\":%s}",lastId_,success_?"true":"false",begin_?"begin":"chunk",static_cast<unsigned long>(received_),verified_?"true":"false");
    return count>0&&static_cast<size_t>(count)<n;
}
