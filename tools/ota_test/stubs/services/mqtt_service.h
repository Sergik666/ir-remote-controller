#pragma once
#include <Arduino.h>
struct MqttService {
    bool busy=false, paused=false;
    unsigned pauses=0, resumes=0;
    bool canPauseForOta() const {return !busy;}
    bool pauseForOta(){if(busy)return false;paused=true;++pauses;return true;}
    void resumeAfterOta(){paused=false;++resumes;}
};
