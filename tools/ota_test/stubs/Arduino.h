#pragma once
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <functional>
extern uint32_t clockMs;
inline unsigned long millis() { return clockMs; }
struct ESPClass {
    unsigned restarts=0;
    void restart(){++restarts;}
    unsigned real=4194304, configured=4194304, sketch=530000, freeSketch=1200000, heap=30000, block=27000;
    unsigned getFlashChipRealSize() {return real;}
    unsigned getFlashChipSize() {return configured;}
    unsigned getSketchSize() {return sketch;}
    unsigned getFreeSketchSpace() {return freeSketch;}
    unsigned getFreeHeap() {return heap;}
    unsigned getMaxFreeBlockSize() {return block;}
    unsigned getMaxAllocHeap() {return block;}
};
extern ESPClass ESP;
struct SerialClass {
    template<class... Args> void printf(const char*, Args...) {}
    void println(const char*) {}
    void flush() {}
};
extern SerialClass Serial;
constexpr int WL_CONNECTED=3;
struct WiFiClass {int value=WL_CONNECTED;int status(){return value;}};
extern WiFiClass WiFi;
