#include "services/web_service.h"
#include <LittleFS.h>

void WebService::begin() {
    if (LittleFS.begin()) {
        Serial.println("LittleFS mounted");
        Dir dir = LittleFS.openDir("/");
        while (dir.next()) {
            Serial.printf("File: %s, Size: %u bytes\n", dir.fileName().c_str(), dir.fileSize());
        }
        server_.serveStatic("/", LittleFS, "/index.html");
        server_.serveStatic("/style.css", LittleFS, "/style.css");
        server_.serveStatic("/app.js", LittleFS, "/app.js");
    } else {
        Serial.println("LittleFS mount failed!");
    }
    server_.on("/api/commands", HTTP_GET, [this]() {
        server_.send(200, "application/json", ir_.commandsJson());
    });
    server_.onNotFound([this]() {
        if (server_.method() == HTTP_POST && server_.uri().startsWith("/api/send/")) {
            handleSendCommand();
        } else {
            server_.send(404, "text/plain", "Not found");
        }
    });
    server_.begin();
    Serial.println("HTTP server started");
}

void WebService::handleSendCommand() {
    if (ir_.sendCommand(server_.uri().substring(10))) {
        server_.send(200, "application/json", "{\"success\":true}");
    } else {
        server_.send(404, "application/json", "{\"error\":\"Unknown command\"}");
    }
}

void WebService::loop() { server_.handleClient(); }
