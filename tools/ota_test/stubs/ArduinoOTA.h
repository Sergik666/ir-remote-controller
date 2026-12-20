#pragma once
#include "Arduino.h"
#include "Updater.h"
#include <cassert>
enum ota_error_t {OTA_AUTH_ERROR, OTA_BEGIN_ERROR, OTA_CONNECT_ERROR, OTA_RECEIVE_ERROR, OTA_END_ERROR};
struct ArduinoOTAClass {
    bool listening=false;
    int cmd=U_FLASH;
    uint16_t port=0;
    unsigned begins=0, ends=0;
    std::function<void()> start, done, tick;
    std::function<void(unsigned,unsigned)> progress;
    std::function<void(ota_error_t)> error;
    void setPort(uint16_t p){port=p;}
    void setPassword(const char* p){assert(strlen(p)>=16);}
    void onStart(std::function<void()> f){start=f;}
    void onEnd(std::function<void()> f){done=f;}
    void onProgress(std::function<void(unsigned,unsigned)> f){progress=f;}
    void onError(std::function<void(ota_error_t)> f){error=f;}
    void begin(bool mdns){assert(!mdns);assert(!listening);listening=true;++begins;}
    void end(){assert(listening);listening=false;++ends;}
    int getCommand(){return cmd;}
    void handle(){assert(listening);if(tick){auto f=tick;tick=nullptr;f();}}
};
extern ArduinoOTAClass ArduinoOTA;
