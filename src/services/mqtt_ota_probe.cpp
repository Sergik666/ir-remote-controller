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
size_t decode(const char* p,size_t n,uint8_t* out,size_t capacity) {
    if(!n||n%4||n>4*(capacity/3)) return 0;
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
bool MqttOtaProbe::append(const char* data,size_t n,uint32_t now) {
#if defined(IR_REMOTE_C3_REMOTE_OTA)
    uint8_t bytes[FAST_BLOCK];
    const size_t block = block_;
#else
    uint8_t bytes[BLOCK];
    const size_t block = BLOCK;
#endif
    const size_t len=decode(data,n,bytes,block);
    const uint32_t remaining=size_-received_;
    if(!len || len!=(remaining>block?block:remaining)) return false;
    if (install_) {
        // Keep one byte unwritten until explicit commit. Even if cancel()
        // calls Update.end(false), the incomplete updater cannot activate.
        if (remaining == len) lastByte_ = bytes[len-1];
        const size_t writeLen = len - (remaining == len ? 1 : 0);
        if ((received_ == 0 && bytes[0] != 0xe9) ||
            (writeLen && !writer_->write(bytes, writeLen))) {
            writer_->cancel(); active_=false; verified_=false; return false;
        }
    }
#if defined(IR_REMOTE_C3_REMOTE_OTA)
    if (mbedtls_sha256_update_ret(&hash_,bytes,len) != 0) {
        if (install_) writer_->cancel();
        active_=verified_=false; return false;
    }
    received_+=len; touched_=now;
#else
    br_sha256_update(&hash_,bytes,len); received_+=len; touched_=now;
#endif
    if(received_==size_) {
#if defined(IR_REMOTE_C3_REMOTE_OTA)
        uint8_t actual[32];
        active_=false; verified_=mbedtls_sha256_finish_ret(&hash_,actual)==0 && memcmp(actual,expected_,32)==0;
#else
        uint8_t actual[32]; br_sha256_out(&hash_,actual);
        active_=false; verified_=memcmp(actual,expected_,32)==0;
#endif
        if (install_ && !verified_) writer_->cancel();
    }
    return true;
}
void MqttOtaProbe::receive(const char* p,size_t n,uint32_t now,bool allowed) {
    expire(now);
    if(reboot_||pending_||n<34||p[0]!='!'||!hex(p+2,32)) return;
    // Group data has no individual acknowledgement. Only the next contiguous
    // block updates the hash. Later blocks and duplicates are ignored.
    if(p[1]=='G') {
        #if defined(IR_REMOTE_C3_REMOTE_OTA)
        const size_t maxFrame = 42 + 4*(block_/3);
#else
        const size_t maxFrame = 362;
#endif
        if(!active_||n<46||n>maxFrame||memcmp(job_,p+2,32)||!hex(p+34,8)) return;
        if(number(p+34)!=received_) return;
        append(p+42,n-42,now);
        return;
    }
    if(p[1]!='B'&&p[1]!='I'&&p[1]!='C'&&p[1]!='D'&&p[1]!='Q') return;
    // Cache the receipt snapshot separately from the streaming hash state.
    if(lastId_[0]&&!memcmp(lastId_,p+2,32)) { pending_=true; return; }
    memcpy(lastId_,p+2,32); lastId_[32]=0;
    action_=p[1]; pending_=true; success_=replyVerified_=false;
    replyReceived_=received_;
    if(action_=='B'||action_=='I') {
#if defined(IR_REMOTE_C3_REMOTE_OTA)
        // Optional 8-hex-digit block size after SHA-256, only on negotiated C3 fast mode.
        if(!allowed||busy()||(n!=106&&n!=114)||!hex(p+34,n-34)) return;
        const size_t requestedBlock = n==114 ? number(p+106) : BLOCK;
        if(requestedBlock!=BLOCK && requestedBlock!=FAST_BLOCK) return;
#else
        if(!allowed||busy()||n!=106||!hex(p+34,72)) return;
#endif
        const uint32_t size=number(p+34);
#if defined(IR_REMOTE_C3_REMOTE_OTA)
        if(size<4096||size>MAX_IMAGE) return;
        if (mbedtls_sha256_starts_ret(&hash_,0) != 0) return;
#else
        if(size<4096||size>1044464) return;
#endif
        const bool installing=action_=='I';
        if (installing && (!writer_ || !writer_->begin(size))) return;
#if defined(IR_REMOTE_C3_REMOTE_OTA)
        block_=requestedBlock;
#endif
        install_=installing;
        memcpy(job_,p+2,32); job_[32]=0;
        for(size_t i=0;i<32;++i) expected_[i]=(digit(p[42+i*2])<<4)|digit(p[43+i*2]);
        size_=size; received_=replyReceived_=0; touched_=now; active_=true; verified_=false;
#if defined(IR_REMOTE_C3_REMOTE_OTA)
        success_=true; return;
#else
        br_sha256_init(&hash_); success_=true; return;
#endif
    }
    if(action_=='C') {
        if (n!=66 || !job_[0] || memcmp(job_,p+34,32) ||
            !install_ || active_ || !verified_ || !writer_) return;
        // SHA-256 is verified, exact size received, and only now the last
        // byte and updater end may schedule the bootloader copy.
        if (!writer_->write(&lastByte_,1) || !writer_->finish()) {
            writer_->cancel(); verified_=false; return;
        }
        reboot_=true; success_=replyVerified_=true; return;
    }
    if(action_=='Q') {
        if(n!=66||!job_[0]||memcmp(job_,p+34,32)) return;
        // Partial cumulative ACK, or final result after digest validation.
        success_=active_||verified_;
        replyVerified_=verified_;
        return;
    }
    // Original single-block mode remains compatible with 1.7.0 servers.
#if defined(IR_REMOTE_C3_REMOTE_OTA)
    if(block_!=BLOCK) return; // Fast mode is grouped only.
#endif
    if(install_||!active_||n<78||n>394||memcmp(job_,p+34,32)||!hex(p+66,8)) return;
    if(number(p+66)!=received_||!append(p+74,n-74,now)) { active_=false; return; }
    replyReceived_=received_;
    replyVerified_=verified_;
    success_=active_||verified_;
}
bool MqttOtaProbe::reply(char* out,size_t n) {
    if(!pending_) return false;
    pending_=false;
    const char* action=action_=='B'?"begin":action_=='I'?"install_begin":action_=='C'?"install_commit":action_=='Q'?"group":"chunk";
    const int count=snprintf(out,n,"{\"request_id\":\"%s\",\"success\":%s,\"action\":\"ota_mqtt_%s\",\"received\":%lu,\"verified\":%s}",lastId_,success_?"true":"false",action,static_cast<unsigned long>(replyReceived_),replyVerified_?"true":"false");
    return count>0&&static_cast<size_t>(count)<n;
}
