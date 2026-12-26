#include "services/ota_service.h"
#include <Update.h>
#include <esp_ota_ops.h>
#include <cassert>
#include <iostream>
uint32_t clockMs=0;
ESPClass ESP; SerialClass Serial; WiFiClass WiFi; UpdateClass Update;
esp_partition_t runningPartition={"app0",1310720},nextPartition={"app1",1310720};
bool hasNext=true;
uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t crc=0xffffffff;
    for(size_t i=0;i<n;++i) {
        crc^=p[i];
        for(int bit=0;bit<8;++bit) crc=(crc>>1)^(0xedb88320U & (0U-(crc&1)));
    }
    return crc^0xffffffff;
}
int main() {
    MqttService mqtt;
    OtaService ota(mqtt);
    ota.begin();
    assert(!ota.configured() && ota.flashReady() && !ota.requestArm());
    hasNext=false;assert(!ota.requestArm(true));hasNext=true;
    mqtt.busy=true;assert(!ota.requestArm(true));mqtt.busy=false;
    auto arm=[&](){assert(ota.requestArm(true));ota.loop();assert(mqtt.paused && ota.active());};
    auto closed=[&](){ota.loop();assert(!ota.active() && !mqtt.paused && !Update.running && Update.installed==0);};
    uint8_t image[4096]={0xe9};
    image[12]=5;image[32]=0x32;image[33]=0x54;image[34]=0xcd;image[35]=0xab;
    uint32_t crc=crc32(image,sizeof(image));
    arm();ota.requestCancel();closed();
    arm();clockMs+=180000;closed();
    arm();WiFi.value=0;closed();WiFi.value=WL_CONNECTED;
    arm();assert(!ota.webStart(nextPartition.size+1,crc));closed();
    arm();assert(ota.webStart(sizeof(image),crc));image[12]=0;
    assert(!ota.webWrite(image,sizeof(image)));assert(Update.received==0);closed();image[12]=5;
    arm();assert(ota.webStart(sizeof(image),crc));image[32]=0;
    assert(!ota.webWrite(image,sizeof(image)));assert(Update.received==0);closed();image[32]=0x32;
    arm();assert(ota.webStart(sizeof(image),crc));assert(ota.webWrite(image,10));assert(Update.received==0);closed();
    arm();assert(ota.webStart(sizeof(image),crc+1));assert(ota.webWrite(image,sizeof(image)));assert(!ota.webEnd());closed();
    arm();assert(ota.webStart(sizeof(image),crc));assert(ota.webWrite(image,sizeof(image)));assert(ota.webEnd());closed();
    arm();assert(ota.webStart(sizeof(image),crc));assert(ota.webWrite(image,sizeof(image)));assert(ota.webEnd());assert(!ota.webStart(sizeof(image),crc));closed();
    arm();assert(ota.webStart(sizeof(image),crc));assert(ota.webWrite(image,10));assert(Update.received==0);
    assert(ota.webWrite(image+10,26));assert(Update.received==36);
    assert(ota.webWrite(image+36,sizeof(image)-36));assert(Update.received==sizeof(image)-1);
    assert(ota.webEnd());assert(ota.webCommit());assert(Update.installed==1 && ESP.restarts==0 && mqtt.paused);
    ota.loop();clockMs+=1000;ota.loop();assert(ESP.restarts==1);
    std::cout<<"C3 local OTA state tests passed: chip/app prefix, CRC, multipart split, size, abort, timeout, no premature commit, restart.\n";
}
