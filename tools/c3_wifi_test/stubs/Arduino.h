#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
extern unsigned long testMillis;
inline unsigned long millis() { return testMillis; }
struct SerialStub {
    std::string log;
    template<class... Args> void printf(const char* format, Args... args) {
        char buffer[1024];
        std::snprintf(buffer, sizeof(buffer), format, args...);
        log += buffer;
    }
    void print(const std::string& value) { log += value; }
    void println(const std::string& value) { log += value + "\n"; }
};
extern SerialStub Serial;
