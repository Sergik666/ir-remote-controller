#include "services/ir_service.h"
#include "ir_commands.h"

void IRService::begin() { sender_.begin(); }

void IRService::sendNec(uint32_t code) {
    sender_.sendNEC(code, 32);
}

bool IRService::sendCommand(const String& name) {
    for (const auto& item : IR_COMMANDS) {
        if (name == item.name) {
            sendNec(item.code);
            Serial.println("Sending: " + name);
            return true;
        }
    }
    return false;
}

String IRService::commandsJson() const {
    String json = "[";
    for (size_t i = 0; i < IR_COMMAND_COUNT; ++i) {
        if (i > 0) json += ",";
        json += "\"";
        json += IR_COMMANDS[i].name;
        json += "\"";
    }
    json += "]";
    return json;
}
