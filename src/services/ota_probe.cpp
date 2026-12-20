#include "services/ota_probe.h"
#include <ESP8266HTTPClient.h>
#include <bearssl/bearssl.h>
#include <cstring>
#if __has_include("remote_ota_config.h")
#include "remote_ota_config.h"
#else
#include "remote_ota_config.example.h"
#endif

bool otaProbeConfigured() {
    size_t n = strlen(REMOTE_OTA_HOST);
    if (n < 4 || n > 100 || !strchr(REMOTE_OTA_HOST,'.') ||
        REMOTE_OTA_HOST[0]=='.' || REMOTE_OTA_HOST[n-1]=='.') return false;
    for (const char* p=REMOTE_OTA_HOST; *p; ++p) {
        const char c=*p;
        if (!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-')) return false;
    }
    return true;
}

const char* runOtaProbe(BearSSL::WiFiClientSecure& transport, const OtaProbeRequest& request, uint32_t& received) {
    received=0;
    if (!otaProbeConfigured()) return "not_configured";
    // Keep the normal 16 KiB TLS receive buffer: no MFLN assumption.
    // MQTT has released its TLS connection before entering this method.
    if (ESP.getFreeHeap()<24000 || ESP.getMaxFreeBlockSize()<17000) return "insufficient_heap";
    HTTPClient http;
    http.setReuse(false);
    http.setTimeout(5000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    const String url=String("https://")+REMOTE_OTA_HOST+"/api/ota/probe";
    if (!http.begin(transport,url)) return "http_begin_failed";
    const char* headers[]={"Transfer-Encoding","Content-Encoding"};
    http.collectHeaders(headers,2);
    http.addHeader("Authorization",String("Bearer ")+request.token);
    http.addHeader("Accept-Encoding","identity");
    const int status=http.GET();
    if (status!=200) {
        Serial.printf("OTA probe HTTPS status=%d\n",status);
        http.end();
        return status<0?"https_failed":"http_rejected";
    }
    if (http.getSize()!=static_cast<int>(request.size) ||
        http.header("Transfer-Encoding").length()!=0 ||
        (http.header("Content-Encoding").length()!=0 && http.header("Content-Encoding")!="identity")) {
        http.end();
        return "invalid_response";
    }
    auto* stream=http.getStreamPtr();
    if (!stream) { http.end(); return "invalid_response"; }
    br_sha256_context hash;
    br_sha256_init(&hash);
    uint8_t buffer[512];
    const unsigned long started=millis();
    unsigned long last=started;
    unsigned int progress=0;
    const char* result="verified";
    while (received<request.size) {
        if (millis()-started>=120000UL || millis()-last>=10000UL) {
            result="download_timeout"; break;
        }
        const int available=stream->available();
        if (available<=0) {
            if (!stream->connected()) { result="incomplete_download"; break; }
            delay(2);
            continue;
        }
        size_t want=static_cast<size_t>(available);
        if (want>sizeof(buffer)) want=sizeof(buffer);
        if (want>request.size-received) want=request.size-received;
        const int n=stream->read(buffer,want);
        if (n<=0) { delay(2); continue; }
        if (!received && buffer[0]!=0xe9) { result="invalid_image"; break; }
        br_sha256_update(&hash,buffer,static_cast<size_t>(n));
        received+=static_cast<uint32_t>(n);
        last=millis();
        const unsigned int bucket=received*10UL/request.size;
        if (bucket>progress) {
            progress=bucket;
            Serial.printf("OTA probe %u%% heap=%u max_block=%u\n",bucket*10,ESP.getFreeHeap(),ESP.getMaxFreeBlockSize());
        }
        yield();
    }
    if (strcmp(result,"verified")==0) {
        uint8_t digest[32];
        br_sha256_out(&hash,digest);
        char hex[65];
        for (size_t i=0;i<sizeof(digest);++i) snprintf(hex+i*2,3,"%02x",digest[i]);
        if (strcmp(hex,request.sha256)!=0) result="hash_mismatch";
    }
    http.end();
    // No Update API, filesystem write or reboot in the diagnostic.
    return result;
}
