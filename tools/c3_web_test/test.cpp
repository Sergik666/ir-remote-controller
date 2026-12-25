#include <cassert>
#include <iostream>
#include "platform/esp32c3_local_web.h"
#include "ir_commands.h"

IRTrace trace;
TestSerial Serial;

int main() {
    WebServer server;
    IRService ir(4);
    ir.begin();
    registerC3LocalWeb(server, ir);
    assert(trace.sends==0);
    assert(server.collected.size()==1 && server.collected[0]=="X-IR-Test-Request");
    assert(server.request(HTTP_GET,"/")==200);
    assert(server.response.find("ESP IR Remote")!=String::npos);
    assert(server.request(HTTP_GET,"/style.css")==200);
    assert(server.request(HTTP_GET,"/app.js")==200);
    assert(server.response.find("X-IR-Test-Request")!=String::npos);
    assert(server.request(HTTP_GET,"/settings")==200);
    assert(server.response.find("Read-only diagnostics")!=String::npos);
    assert(server.request(HTTP_GET,"/ir-test")==200);
    assert(server.response.find("href=\"/style.css\"")!=String::npos);
    assert(server.response.find("class=\"remote ir-test\"")!=String::npos);
    assert(server.response.find("color-scheme:dark")!=String::npos);
    assert(server.response.find("href=\"/settings\"")!=String::npos);
    assert(server.request(HTTP_GET,"/favicon.ico")==204);
    assert(server.request(HTTP_GET,"/api/mqtt/status")==200);
    assert(server.response=="{\"status\":\"disabled\"}");
    assert(server.request(HTTP_GET,"/api/commands")==200);
    assert(server.response==ir.commandsJson());
    for(const auto& command:IR_COMMANDS) {
        const String path=String("/api/send/")+command.name;
        assert(server.request(HTTP_POST,path,"1")==200);
        assert(trace.code==command.code && trace.bits==32);
        assert(server.response=="{\"success\":true}");
    }
    assert(trace.sends==13 && server.notFound==0);
    assert(server.request(HTTP_POST,"/api/send/on")==403);
    assert(server.request(HTTP_POST,"/api/send/on","0")==403);
    assert(server.request(HTTP_GET,"/api/send/on","1")==404);
    assert(server.request(HTTP_POST,"/api/send/unknown","1")==404);
    assert(server.request(HTTP_POST,"/api/settings/ota/arm","1")==404);
    assert(trace.sends==13);
    std::cout << "C3 web tests passed: shared assets, exact routes, all 13 commands, header gate, MQTT disabled, unsupported action rejected\n";
}
