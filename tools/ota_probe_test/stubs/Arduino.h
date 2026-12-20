#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <algorithm>
struct String:std::string {
    using std::string::string;
    String(const std::string& v):std::string(v){}
    String operator+(const char* v) const{return String(static_cast<const std::string&>(*this)+v);}
};
extern unsigned long clockMs;
inline unsigned long millis(){return clockMs;}
inline void delay(unsigned n){clockMs+=n;}
inline void yield(){++clockMs;}
struct EspFake{unsigned heap=30000,block=26000;unsigned getFreeHeap(){return heap;}unsigned getMaxFreeBlockSize(){return block;}};
extern EspFake ESP;
struct SerialFake{template<class... A> void printf(const char*,A...){}};
extern SerialFake Serial;
