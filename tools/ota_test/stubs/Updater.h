#pragma once
#include <cstddef>
#include <cstdint>
constexpr int U_FLASH=0, U_FS=100;
struct UpdateClass {
    bool running=false;
    unsigned cancelled=0, installed=0;
    size_t expected=0, received=0;
    bool isRunning(){return running;}
    void abort(){running=false;++cancelled;}
    bool begin(size_t n,int){running=true;expected=n;received=0;return true;}
    size_t write(uint8_t*,size_t n){if(!running)return 0;received+=n;return n;}
    bool end(bool evenIfRemaining){bool ok=running && expected && (evenIfRemaining||received==expected);running=false;if(ok)++installed;else ++cancelled;return ok;}
};
extern UpdateClass Update;
