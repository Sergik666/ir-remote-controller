#include <cassert>
#include <iostream>
#include "services/ir_service.h"

IRTrace trace;
TestSerial Serial;

int main() {
    IRService ir(4);
    ir.begin();
    assert(trace.pin == 4 && trace.beginnings == 1 && trace.sends == 0);
    const struct { const char* name; uint32_t code; } commands[] = {
        {"on", 0xFFA25D}, {"off", 0xFFE21D}, {"timer", 0xFF629D},
        {"mode1", 0xFF22DD}, {"mode2", 0xFFC23D}, {"mode3", 0xFFE01F},
        {"mode4", 0xFF906F}, {"mode5", 0xFF6897}, {"mode6", 0xFFB04F},
        {"mode7", 0xFF30CF}, {"mode8", 0xFF7A85},
        {"brightness_up", 0xFF5AA5}, {"brightness_down", 0xFF10EF}
    };
    unsigned sent = 0;
    for (const auto& command : commands) {
        assert(ir.sendCommand(command.name));
        assert(trace.code == command.code && trace.bits == 32);
        assert(trace.sends == ++sent);
    }
    assert(!ir.sendCommand("unknown"));
    assert(!ir.sendCommand(""));
    assert(trace.sends == 13);
    assert(ir.commandsJson() == "[\"on\",\"off\",\"timer\",\"mode1\",\"mode2\",\"mode3\",\"mode4\",\"mode5\",\"mode6\",\"mode7\",\"mode8\",\"brightness_up\",\"brightness_down\"]");
    std::cout << "IR test passed: 13 NEC codes, no automatic send, invalid commands rejected\n";
}
