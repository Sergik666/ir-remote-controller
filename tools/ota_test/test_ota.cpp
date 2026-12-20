#include "services/ota_service.h"
#include <ArduinoOTA.h>
#include <Updater.h>
#include <cassert>
#include <iostream>
uint32_t clockMs=0;
ESPClass ESP; SerialClass Serial; WiFiClass WiFi;
ArduinoOTAClass ArduinoOTA; UpdateClass Update;
int main(){
    MqttService mqtt;OtaService ota(mqtt);
    ota.begin();assert(ota.configured() && ota.flashReady() && !ota.active() && !ArduinoOTA.listening);
    assert(ArduinoOTA.port==8266);
    ESP.freeSketch=100;assert(!ota.requestArm());ESP.freeSketch=1200000;
    WiFi.value=0;assert(!ota.requestArm());WiFi.value=WL_CONNECTED;
    mqtt.busy=true;assert(!ota.requestArm());mqtt.busy=false;
    assert(ota.requestArm());assert(!ota.requestArm());assert(!mqtt.paused);
    ota.loop();assert(mqtt.paused && ArduinoOTA.listening && ota.remainingSeconds()==180);
    ota.requestCancel();ota.loop();assert(!ota.active()&&!mqtt.paused&&!ArduinoOTA.listening);
    assert(strcmp(ota.state(),"cancelled")==0);
    assert(ota.requestArm());ota.loop();clockMs+=179999;ota.loop();assert(ota.remainingSeconds()==1);
    clockMs++;ota.loop();assert(!ota.active()&&!mqtt.paused && strcmp(ota.state(),"expired")==0);
    assert(ota.requestArm());ota.loop();WiFi.value=0;ota.loop();assert(!ota.active() && !mqtt.paused);
    WiFi.value=WL_CONNECTED;
    assert(ota.requestArm());ESP.heap=6000;ota.loop();assert(!ota.active()&&!mqtt.paused && strcmp(ota.state(),"insufficient_heap")==0);ESP.heap=30000;
    assert(ota.requestArm());ota.loop();ArduinoOTA.error(OTA_AUTH_ERROR);ota.loop();assert(!ota.active()&&!mqtt.paused);
    assert(ota.requestArm());ota.loop();ArduinoOTA.tick=[](){ArduinoOTA.cmd=U_FS;Update.running=true;ArduinoOTA.start();assert(!Update.running);ArduinoOTA.error(OTA_END_ERROR);};
    ota.loop();assert(!ota.active()&&!mqtt.paused&&strcmp(ota.state(),"filesystem_rejected")==0);
    assert(ota.requestArm());ota.loop();ArduinoOTA.tick=[](){ArduinoOTA.cmd=U_FLASH;Update.running=true;ArduinoOTA.start();ArduinoOTA.error(OTA_RECEIVE_ERROR);};
    ota.loop();assert(!ota.active()&&!mqtt.paused&&!Update.running);
    assert(mqtt.pauses==mqtt.resumes && ArduinoOTA.begins==ArduinoOTA.ends);
    uint8_t image[4096]={0xe9};
    // Reference CRC32 of E9 + 4095 zero bytes (Python zlib).
    constexpr uint32_t crc=0x1206fbf1;
    auto armWeb=[&](){assert(ota.requestArm(true));ota.loop();assert(mqtt.paused&&!ArduinoOTA.listening);};
    armWeb();assert(ota.webStart(sizeof(image),crc));assert(ota.webWrite(image,sizeof(image)));
    assert(Update.received==sizeof(image)-1);assert(ota.webEnd());ota.webAbort("invalid_image");ota.loop();
    assert(!ota.active()&&!mqtt.paused&&Update.installed==0);
    armWeb();assert(ota.webStart(sizeof(image),crc));assert(ota.webWrite(image,100));ota.loop();
    assert(!ota.active()&&Update.installed==0);
    armWeb();assert(ota.webStart(sizeof(image),crc+1));assert(ota.webWrite(image,sizeof(image)));assert(!ota.webEnd());ota.loop();
    assert(!ota.active()&&Update.installed==0);
    armWeb();assert(ota.webStart(sizeof(image),crc));assert(ota.webWrite(image,sizeof(image)));assert(ota.webEnd());
    assert(!ota.webStart(sizeof(image),crc));ota.loop();assert(Update.installed==0);
    armWeb();assert(!ota.webStart(ESP.freeSketch+1,crc));ota.loop();assert(Update.installed==0);
    armWeb();assert(ota.webStart(sizeof(image),crc));assert(ota.webWrite(image,100));
    assert(ota.webWrite(image+100,sizeof(image)-100));assert(ota.webEnd());assert(ota.webCommit());
    assert(Update.installed==1&&mqtt.paused&&ESP.restarts==0);ota.loop();clockMs+=1000;ota.loop();assert(ESP.restarts==1);
    std::cout<<"Browser OTA tests passed.\n";
    std::cout<<"OTA lifecycle tests passed: gate, cancel, timeout, Wi-Fi loss, low heap, invalid password, filesystem rejection, receive failure.\n";
}
