#pragma once
constexpr int U_FLASH=0, U_FS=100;
struct UpdateClass {
    bool running=false;
    unsigned cancelled=0;
    bool isRunning(){return running;}
    bool end(bool){running=false;++cancelled;return false;}
};
extern UpdateClass Update;
